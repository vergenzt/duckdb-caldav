#pragma once

#include <string>

namespace duckdb {
namespace gcal {

class IAuthProvider {
public:
	virtual ~IAuthProvider() = default;

	// The value for the `Authorization` header of the next request.
	virtual std::string GetAuthorizationHeader() = 0;

	// Called after the API rejected `rejected_header` with a 401. Returns true if a different
	// header is now available and the request is worth retrying once.
	virtual bool Refresh(const std::string &rejected_header) {
		return false;
	}
};

} // namespace gcal
} // namespace duckdb
