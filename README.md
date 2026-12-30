# glacier-gsync

Google sync components for Glacier/NemoMobile using official Google APIs (no
CalDAV / `org.nemomobile.googleauth` / `org.nemomobile.social`).

## Build

```sh
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j4
cmake --install build
```

The package installs all three Buteo client plugins, their client/sync profiles,
and the QMF OAuth2 credentials plugin in one install tree.

## Structure

| Directory | Plugin | Sync profile | Data / API |
| --- | --- | --- | --- |
| `calendar/` | `libgooglecalendar-client.so` | `google.Calendars` | Google Calendar API v3 → mkcal (`google-calendar` notebooks) |
| `contacts/` | `libgooglecontacts-client.so` | `google.Contacts` | People API `people/me/connections` → QtContacts (`org.nemomobile.contacts.sqlite`) |
| `mail/` | `libgooglemail-client.so` | `google.Mail` | Gmail API `format=raw` → QMF message store; `libgooglemailcredentials.so` provides signon OAuth2 tokens for QMF SMTP (`auth/plugin=googleoauth2`) |

## Account wiring

- OAuth client credentials are read from `/etc/glacier-accounts/google-oauth.json`
  (`client_id`, `client_secret`, optional `scope`).
- `glacier-settings-accounts` creates per-account Buteo sync profiles named
  `<template>-<accountId>` (with `accountid` key) when a Google account is
  added, e.g. `google.Mail-4`, `google.Calendars-4`, `google.Contacts-4`.
  The `-<id>` separator is required because Buteo registers
  `com.buteo.msyncd.plugin.<profileName>` on D-Bus, and a final component
  starting with a digit is not a valid D-Bus bus name.
- Incoming mail is downloaded through the Gmail API; native QMF IMAP retrieval
  is disabled (`imap4/enabled=false`) to avoid duplicate sync and signon-ui
  prompts. Outgoing SMTP uses `libgooglemailcredentials.so`, which obtains
  tokens from signond with `NoUserInteractionPolicy`.

## Google Cloud project

Enable Calendar API, People API and Gmail API for the OAuth client configured
in `/etc/glacier-accounts/google-oauth.json`.
