#include "storage/calendar_transaction.hpp"
#include "storage/calendar_catalog.hpp"

#include "duckdb/common/exception.hpp"

#include "calendar/transport/client_factory.hpp"
#include "calendar/transport/authenticating_http_client.hpp"

namespace duckdb {

CalendarTransaction::CalendarTransaction(CalendarCatalog &catalog, TransactionManager &manager, ClientContext &context)
    : Transaction(manager, context), calendar_catalog(catalog) {
}

CalendarTransaction::~CalendarTransaction() = default;

CalendarTransaction &CalendarTransaction::Get(ClientContext &context, Catalog &catalog) {
	return Transaction::Get(context, catalog).Cast<CalendarTransaction>();
}

gcal::GoogleCalendarClient &CalendarTransaction::GetClient(ClientContext &context) {
	// Without this lock two threads racing the `if (!client)` check would both construct, and the
	// second's assignment would destroy the first's GoogleCalendarClient while that thread was still
	// using it -- leaving its BaseResource::headers reference dangling, which showed up as a hang
	// spinning inside std::map copy-assignment rather than a clean crash.
	std::lock_guard<std::mutex> guard(client_lock);
	if (!client) {
		http = make_uniq<gcal::AuthenticatingHttpClient>(gcal::CreateHttpClient(context), calendar_catalog.GetAuth());
		client = make_uniq<gcal::GoogleCalendarClient>(*http);
	}
	return *client;
}

} // namespace duckdb
