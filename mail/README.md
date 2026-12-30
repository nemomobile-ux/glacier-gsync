# Mail (Google Gmail)

Mail uses the existing Glacier/Nemo accounts + mail stack (QMF / nemo-qml-plugin-email).

Current status:
- Google account/service is created by `glacier-settings-accounts` (`google-gmail` service).
- OAuth2 tokens (access/refresh) are stored in the account settings; signon identity is created.
- XOAUTH2/IMAP integration depends on the mail backend reading the account credentials.

TODO:
- Verify Gmail XOAUTH2 in the Nemo mail stack.
- Add automatic token refresh wiring for mail backend if needed.
