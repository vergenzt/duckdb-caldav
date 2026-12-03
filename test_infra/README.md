# Test credentials via OpenTofu / Terraform

Creates a throwaway Google **service account** for testing the extension. It
reads and writes its **own** calendar, so there's nothing to share. OpenTofu or
Terraform enables the Calendar API and creates the account. The JSON key is
minted separately with `gcloud` into `sa.json` (gitignored), so it never ends up
in Terraform state.

## Setup

1. Have a GCP project you can administer, and install the
   [Google Cloud SDK](https://cloud.google.com/sdk/docs/install).
2. Log in with `gcloud auth login` and
   [`gcloud auth application-default login`](https://cloud.google.com/docs/authentication/provide-credentials-adc).
3. Copy `terraform.tfvars.example` to `terraform.tfvars` and set `project_id`.
4. Run `make test-infra-up` from the repo root. It applies, mints `sa.json`, and
   prints a ready-to-use `ATTACH` statement. `make test-infra-down` tears it all
   down.

## Use

```sql
ATTACH 'me' AS cal (TYPE google_calendar,
  auth_token_cmd 'oauth2l fetch --credentials /abs/path/test_infra/sa.json --scope calendar');
```

To keep the key out of the filesystem, store it as a
[1Password document](https://developer.1password.com/docs/cli/reference/management-commands/document/)
and pipe it in with `op document get … | oauth2l fetch --credentials /dev/stdin …`.

`test/sql/live.test` runs only when `GOOGLE_CALENDAR_OAUTH_TOKEN` and
`GOOGLE_CALENDAR_PRIMARY_ID` are set.
