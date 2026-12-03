output "service_account_email" {
  description = "Email of the test service account. Its primary calendar is the is_primary row of cal.calendars; pass this to `gcloud iam service-accounts keys create`."
  value       = google_service_account.test.email
}

output "key_file_path" {
  description = "Conventional path where `make test-infra-up` writes the JSON key, from which oauth2l mints access tokens."
  value       = abspath("${path.module}/sa.json")
}

output "attach_sql" {
  description = "Ready-to-paste DuckDB statement to attach the service account's calendars once the key exists on disk."
  value       = "ATTACH 'me' AS cal (TYPE google_calendar, auth_token_cmd 'oauth2l fetch --credentials ${abspath("${path.module}/sa.json")} --scope calendar');"
}
