#include "calendar/transport/mock_http_client.hpp"
#include <stdexcept>

namespace duckdb {
namespace gcal {

HttpResponse MockHttpClient::Execute(const HttpRequest &request) {
	std::lock_guard<std::mutex> guard(lock);
	if (responseIndex < responses.size()) {
		const auto &expected = expected_authorization[responseIndex];
		if (!expected.empty()) {
			auto it = request.headers.find("Authorization");
			auto actual = it == request.headers.end() ? std::string("<none>") : it->second;
			if (actual != expected) {
				throw std::runtime_error("MockHttpClient: request " + std::to_string(responseIndex) +
				                         " expected Authorization '" + expected + "', got '" + actual + "'");
			}
		}
		return responses[responseIndex++];
	}
	throw std::runtime_error("MockHttpClient: No more responses queued");
}

void MockHttpClient::AddResponse(HttpResponse response, std::string expect_authorization) {
	std::lock_guard<std::mutex> guard(lock);
	responses.push_back(std::move(response));
	expected_authorization.push_back(std::move(expect_authorization));
}
} // namespace gcal
} // namespace duckdb
