#include "calendar/auth/token_auth.hpp"

#include <cstdio>
#include <cstdlib>

#ifndef _WIN32
#include <sys/wait.h>
#endif

#include "duckdb/common/exception.hpp"

namespace duckdb {
namespace gcal {

#ifdef _WIN32
#define GCAL_POPEN  _popen
#define GCAL_PCLOSE _pclose
#else
#define GCAL_POPEN  popen
#define GCAL_PCLOSE pclose
#endif

static std::string Trim(const std::string &s) {
	const char *ws = " \t\r\n";
	auto begin = s.find_first_not_of(ws);
	if (begin == std::string::npos) {
		return "";
	}
	auto end = s.find_last_not_of(ws);
	return s.substr(begin, end - begin + 1);
}

TokenAuth::TokenAuth(std::string token_env, std::string token_cmd, std::function<void()> check_cmd_allowed)
    : token_env(std::move(token_env)), token_cmd(std::move(token_cmd)),
      check_cmd_allowed(std::move(check_cmd_allowed)) {
}

std::string TokenAuth::ReadEnvToken() const {
	if (token_env.empty()) {
		return "";
	}
	const char *raw = std::getenv(token_env.c_str());
	return raw ? Trim(raw) : "";
}

bool TokenAuth::HasTokenSource() const {
	return !token_cmd.empty() || !ReadEnvToken().empty();
}

std::string TokenAuth::RunTokenCommand() {
	if (check_cmd_allowed) {
		check_cmd_allowed();
	}
	// popen runs the command via `sh -c`. Only stdout is captured, and all of it (trimmed) is the
	// token. stderr and stdin stay attached to the terminal, so the command can prompt the user there.
	FILE *pipe = GCAL_POPEN(token_cmd.c_str(), "r");
	if (!pipe) {
		throw IOException("google_calendar: could not start auth_token_cmd");
	}
	std::string output;
	char buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), pipe)) > 0) {
		output.append(buf, n);
	}
	int status = GCAL_PCLOSE(pipe);
#ifndef _WIN32
	if (status != -1 && WIFEXITED(status)) {
		status = WEXITSTATUS(status);
	}
#endif
	// Never include `output` in errors: it may contain a credential.
	if (status != 0) {
		throw IOException("google_calendar: auth_token_cmd exited with status %d", status);
	}
	auto result = Trim(output);
	if (result.empty()) {
		throw IOException("google_calendar: auth_token_cmd succeeded but printed no token on stdout");
	}
	// Anything else on stdout (e.g. a prompt) would corrupt the Authorization header.
	if (result.find_first_of(" \t\r\n") != std::string::npos) {
		throw IOException("google_calendar: auth_token_cmd must print only the access token on stdout, but its "
		                  "output contained whitespace; send any other output to stderr");
	}
	return result;
}

std::string TokenAuth::GetAuthorizationHeader() {
	std::lock_guard<std::mutex> guard(lock);
	if (token.empty()) {
		token = ReadEnvToken();
	}
	if (token.empty()) {
		if (token_cmd.empty()) {
			throw InvalidInputException(
			    "google_calendar: no access token available. Set the environment variable '%s', or pass "
			    "auth_token_cmd to ATTACH.",
			    token_env);
		}
		token = RunTokenCommand();
	}
	return "Bearer " + token;
}

bool TokenAuth::Refresh(const std::string &rejected_header) {
	// Holding the lock while the command runs makes concurrent 401s wait for a single refresh.
	std::lock_guard<std::mutex> guard(lock);
	if (!token.empty() && "Bearer " + token != rejected_header) {
		return true; // another thread already refreshed since this request was sent
	}
	if (token_cmd.empty()) {
		return false;
	}
	auto fresh = RunTokenCommand();
	if (fresh == token) {
		return false; // retrying with the same token would just 401 again
	}
	token = std::move(fresh);
	return true;
}

} // namespace gcal
} // namespace duckdb
