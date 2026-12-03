#pragma once

#include "duckdb/transaction/transaction.hpp"

#include "calendar/client.hpp"
#include "calendar/transport/http_client.hpp"

#include <memory>
#include <mutex>

namespace duckdb {
class CalendarCatalog;

class CalendarTransaction : public Transaction {
public:
	CalendarTransaction(CalendarCatalog &catalog, TransactionManager &manager, ClientContext &context);
	~CalendarTransaction() override;

	static CalendarTransaction &Get(ClientContext &context, Catalog &catalog);

	// Lazily builds the per-statement HTTP client, authenticated via the catalog's shared auth. Safe to call from
	// several executor threads at once: a single statement can init this from more than one pipeline
	// (e.g. a DELETE whose filter carries a correlated subquery), and the members below are built once
	// and then only read.
	gcal::GoogleCalendarClient &GetClient(ClientContext &context);

private:
	CalendarCatalog &calendar_catalog;
	// Guards the one-time construction of http/client below -- not their later use, which is
	// read-only (HttpLibClient builds a fresh httplib::Client per Execute, and the token lives in the
	// catalog's thread-safe TokenAuth, read per request).
	std::mutex client_lock;
	std::unique_ptr<gcal::IHttpClient> http;
	std::unique_ptr<gcal::GoogleCalendarClient> client;
};

} // namespace duckdb
