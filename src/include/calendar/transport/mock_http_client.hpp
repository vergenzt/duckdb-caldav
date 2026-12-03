#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "calendar/transport/http_client.hpp"
#include "calendar/transport/http_type.hpp"

namespace duckdb {
namespace gcal {

class MockHttpClient : public IHttpClient {
public:
	HttpResponse Execute(const HttpRequest &request) override;
	// `expect_authorization`, if non-empty, must match the request's Authorization header.
	void AddResponse(HttpResponse response, std::string expect_authorization = "");

private:
	std::mutex lock; // responses are consumed from DuckDB executor threads, which may run concurrently
	size_t responseIndex = 0;
	std::vector<HttpResponse> responses;
	std::vector<std::string> expected_authorization;
};
} // namespace gcal
} // namespace duckdb
