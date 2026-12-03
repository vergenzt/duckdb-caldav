#pragma once

#include <memory>

#include "calendar/auth/auth_provider.hpp"
#include "calendar/transport/http_client.hpp"

namespace duckdb {
namespace gcal {

// Sets the Authorization header on every request (so a refreshed token takes effect immediately),
// and on a 401 asks the auth provider to refresh and retries the request once. Retrying is safe
// even for writes: the API rejected the request before acting on it.
class AuthenticatingHttpClient : public IHttpClient {
public:
	AuthenticatingHttpClient(std::unique_ptr<IHttpClient> inner, std::shared_ptr<IAuthProvider> auth)
	    : inner(std::move(inner)), auth(std::move(auth)) {
	}

	HttpResponse Execute(const HttpRequest &request) override {
		HttpRequest req = request;
		req.headers["Authorization"] = auth->GetAuthorizationHeader();
		HttpResponse response = inner->Execute(req);
		if (response.statusCode == 401 && auth->Refresh(req.headers["Authorization"])) {
			req.headers["Authorization"] = auth->GetAuthorizationHeader();
			response = inner->Execute(req);
		}
		return response;
	}

private:
	std::unique_ptr<IHttpClient> inner;
	std::shared_ptr<IAuthProvider> auth;
};

} // namespace gcal
} // namespace duckdb
