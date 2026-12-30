# Releasing Parcel Blood

The app reads the same signed list as the Rust app (`latest.json` and `latest.json.sig` on the latest release of
`parcelrs/parcel`) and only takes what stands under `"blood"`. Without that entry it says it is up to date.

1. Raise `VERSION` in `src/window/start_view.blood`; `bundle.sh` puts it in the app.
2. `PARCEL_SIGN_IDENTITY="Developer ID Application: …" ./bundle.sh`, then notarize and staple as the Rust app's
   `docs/RELEASING.md` has it. Never ship one signed with an "Apple Development" certificate: it carries an e-mail address.
3. `ditto -c -k --keepParent --norsrc --noextattr --noqtn "Parcel Blood.app" Parcel-Blood-aarch64-apple-darwin.zip`
4. Add to `latest.json`, beside `"stable"`:

```json
"blood": {
  "version": "0.2.0",
  "changes": [{ "kind": "new", "title": "What changed, in a short line", "detail": "" }],
  "artifacts": { "aarch64-apple-darwin": { "url": "https://…/Parcel-Blood-aarch64-apple-darwin.zip", "sha256": "…" } }
}
```

5. Sign the list again (`release_sign` in the Rust app's repository) and upload the list, its signature and the zip.

To try one without publishing, start the app with `PARCEL_UPDATE_URL=file:///…/latest.json`. A list at an address of your
own needs no signature, but a wrong one is still refused.

Who chose Nightly in Settings › Updates takes the newer of the `blood` and `blood-nightly` channels of the manifest; everyone
else sees only `blood`.
