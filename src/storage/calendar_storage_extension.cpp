#include "storage/calendar_storage_extension.hpp"
#include "storage/calendar_catalog.hpp"
#include "storage/calendar_transaction_manager.hpp"

#include "duckdb/main/attached_database.hpp"
#include "duckdb/main/database.hpp"
#include "duckdb/main/settings.hpp"
#include "duckdb/parser/parsed_data/attach_info.hpp"
#include "duckdb/common/exception/binder_exception.hpp"
#include "duckdb/common/case_insensitive_map.hpp"
#include "duckdb/common/types/value.hpp"
#include "duckdb/common/types/interval.hpp"
#include "duckdb/common/types/timestamp.hpp"

namespace duckdb {

static unique_ptr<Catalog> CalendarAttach(optional_ptr<StorageExtensionInfo> storage_info, ClientContext &context,
                                          AttachedDatabase &db, const string &name, AttachInfo &info,
                                          AttachOptions &options) {
	if (info.options.find("secret") != info.options.end()) {
		throw BinderException("google_calendar no longer uses secrets; pass auth_token_env and/or auth_token_cmd "
		                      "to ATTACH instead");
	}

	// Auth: no credential is stored, only where to get an access token at use time.
	//   auth_token_env  env var holding a token (default GOOGLE_CALENDAR_OAUTH_TOKEN); used as-is if set
	//   auth_token_cmd  shell command printing a token; run when the env var is unset/empty, and again
	//                   whenever the API answers 401
	// Obtaining/refreshing tokens is left to external tools (oauth2l, gcloud). See TokenAuth.
	auto get_string_option = [&](const char *key) -> string {
		auto it = info.options.find(key);
		if (it == info.options.end() || it->second.IsNull()) {
			return "";
		}
		if (it->second.type().id() != LogicalTypeId::VARCHAR) {
			throw BinderException("%s must be a string", key);
		}
		return StringValue::Get(it->second);
	};
	auto token_env = get_string_option("auth_token_env");
	if (token_env.empty()) {
		token_env = gcal::DEFAULT_AUTH_TOKEN_ENV;
	}
	auto token_cmd = get_string_option("auth_token_cmd");
	// The auth outlives this context (it lives on the catalog), so check the setting against the
	// database each time the command is about to run rather than capturing it now.
	auto &instance = DatabaseInstance::GetDatabase(context);
	auto check_cmd_allowed = [&instance]() {
		if (!Settings::Get<EnableExternalAccessSetting>(instance)) {
			throw PermissionException(
			    "google_calendar: auth_token_cmd cannot run while enable_external_access is disabled");
		}
	};
	auto auth = std::make_shared<gcal::TokenAuth>(token_env, token_cmd, check_cmd_allowed);

	auto catalog = make_uniq<CalendarCatalog>(db, info.path, std::move(auth));

	// Optional default_calendars: the fixed set of calendar ids the `events` fan-out is limited to when
	// a query carries no calendar_id predicate of its own. Accepts a single id or a LIST of them:
	//   default_calendars 'a@example.com'
	//   default_calendars ['a@example.com', getenv('DST_CALENDAR_ID')]
	// Scoping this way also removes the calendarList lookup from every scan.
	auto cals_it = info.options.find("default_calendars");
	if (cals_it != info.options.end()) {
		auto &v = cals_it->second;
		vector<Value> entries;
		if (v.type().id() == LogicalTypeId::LIST) {
			entries = ListValue::GetChildren(v);
		} else if (v.type().id() == LogicalTypeId::VARCHAR) {
			entries.push_back(v);
		} else {
			throw BinderException("default_calendars must be a calendar id or a LIST of them, e.g. "
			                      "default_calendars ['a@example.com', 'b@group.calendar.google.com']");
		}
		if (entries.empty()) {
			throw BinderException(
			    "default_calendars is empty; omit the option entirely to scan every calendar in the account");
		}
		case_insensitive_set_t seen;
		for (auto &entry : entries) {
			// A NULL here is almost always a getenv()/getvariable() that did not resolve. Skipping it
			// would silently shrink the scan window and quietly drop events, so refuse instead.
			if (entry.IsNull()) {
				throw BinderException("default_calendars contains a NULL calendar id (an unresolved "
				                      "getenv()/getvariable()?); every entry must be a non-NULL calendar id");
			}
			auto id = entry.ToString();
			if (id.empty()) {
				throw BinderException("default_calendars contains an empty calendar id");
			}
			// Duplicates would scan the same calendar twice and emit each event twice.
			if (seen.insert(id).second) {
				catalog->default_calendars.push_back(id);
			}
		}
		catalog->has_default_calendars = true;
	}

	// Optional default window that lets an unbounded scan (and thus MERGE / unqualified
	// UPDATE/DELETE) fall back to a time range instead of erroring. Configure with any two of
	// {default_window_start, default_window_end, default_window_length}, or length alone:
	//   default_window_length alone            -> dynamic [now - length/2, now + length/2] (per query)
	//   default_window_start + default_window_end    -> static [start, end]
	//   default_window_start + default_window_length -> static [start, start + length]
	//   default_window_end   + default_window_length -> static [end - length, end]
	// default_window_length accepts ISO ('P90D') or friendly ('3 months') intervals; start/end are
	// TIMESTAMP WITH TIME ZONE.
	auto s_it = info.options.find("default_window_start");
	auto e_it = info.options.find("default_window_end");
	auto w_it = info.options.find("default_window_length");
	bool has_s = s_it != info.options.end();
	bool has_e = e_it != info.options.end();
	bool has_w = w_it != info.options.end();
	if (has_s || has_e || has_w) {
		auto to_ts = [](const Value &v, const char *name) {
			string err;
			auto out = v.DefaultTryCastAs(LogicalType::TIMESTAMP_TZ, &err);
			if (!out) {
				throw BinderException(string(name) + " must be a TIMESTAMP WITH TIME ZONE: " + err);
			}
			return out->GetValue<timestamp_tz_t>();
		};
		auto to_iv = [](const Value &v) {
			string err;
			auto out = v.DefaultTryCastAs(LogicalType::INTERVAL, &err);
			if (!out) {
				throw BinderException("default_window_length must be an INTERVAL (e.g. 'P90D', '3 months'): " + err);
			}
			return IntervalValue::Get(*out);
		};
		if (has_s && has_e && has_w) {
			throw BinderException(
			    "specify at most two of default_window_start / default_window_end / default_window_length");
		} else if (has_w && !has_s && !has_e) {
			catalog->default_window_length = to_iv(w_it->second);
			catalog->default_is_dynamic = true;
		} else if (has_s && has_e) {
			catalog->default_window_start = to_ts(s_it->second, "default_window_start");
			catalog->default_window_end = to_ts(e_it->second, "default_window_end");
		} else if (has_s && has_w) {
			auto s = to_ts(s_it->second, "default_window_start");
			catalog->default_window_start = s;
			catalog->default_window_end = timestamp_tz_t(Interval::Add(timestamp_t(s.value), to_iv(w_it->second)));
		} else if (has_e && has_w) {
			auto e = to_ts(e_it->second, "default_window_end");
			auto w = to_iv(w_it->second);
			interval_t neg {-w.months, -w.days, -w.micros};
			catalog->default_window_start = timestamp_tz_t(Interval::Add(timestamp_t(e.value), neg));
			catalog->default_window_end = e;
		} else {
			throw BinderException("default_window_start / default_window_end must be paired with each other "
			                      "or with default_window_length");
		}
		catalog->has_default_window = true;
	}

	catalog->LoadCatalog(context);
	return std::move(catalog);
}

static unique_ptr<TransactionManager> CalendarCreateTransactionManager(optional_ptr<StorageExtensionInfo> storage_info,
                                                                       AttachedDatabase &db, Catalog &catalog) {
	auto &calendar_catalog = catalog.Cast<CalendarCatalog>();
	return make_uniq<CalendarTransactionManager>(db, calendar_catalog);
}

CalendarStorageExtension::CalendarStorageExtension() {
	attach = CalendarAttach;
	create_transaction_manager = CalendarCreateTransactionManager;
}

} // namespace duckdb
