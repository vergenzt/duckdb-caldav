#pragma once

#include <functional>
#include <mutex>
#include <string>

#include "calendar/auth/auth_provider.hpp"

namespace duckdb {
namespace gcal {

constexpr const char *DEFAULT_AUTH_TOKEN_ENV = "GOOGLE_CALENDAR_OAUTH_TOKEN";

// Bearer-token auth whose token comes from outside the extension:
//   - initially from the environment variable `token_env`, if it is set and non-empty;
//   - otherwise, and again whenever the API answers 401, from the stdout of `token_cmd` (run via
//     `sh -c`), which must be the token alone (surrounding whitespace is trimmed).
// The command owns any refresh-token storage/rotation; the extension only ever sees access tokens,
// and never persists them.
// One instance is shared by every transaction of an attached catalog, so a refreshed token
// outlives the statement that refreshed it. Thread-safe; concurrent 401s run the command once.
class TokenAuth : public IAuthProvider {
public:
	// `check_cmd_allowed` is invoked before every command run and should throw if running
	// external commands is not permitted (e.g. enable_external_access = false).
	TokenAuth(std::string token_env, std::string token_cmd, std::function<void()> check_cmd_allowed);

	std::string GetAuthorizationHeader() override;
	bool Refresh(const std::string &rejected_header) override;

	// True if a token can be obtained without running anything, or a command is configured.
	bool HasTokenSource() const;

private:
	std::string token_env;
	std::string token_cmd;
	std::function<void()> check_cmd_allowed;

	std::mutex lock;
	std::string token; // empty until first use

	std::string ReadEnvToken() const;
	std::string RunTokenCommand();
};

} // namespace gcal
} // namespace duckdb
