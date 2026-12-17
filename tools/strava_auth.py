#!/usr/bin/env python3
"""One-time Strava sign-in to get the refresh token the clock needs.

Run it on a computer with a browser, and have the runner sign in to *their own*
Strava account when the page opens. It prints the refresh token to type into the
clock's setup page. Uses only the Python standard library.

    python3 tools/strava_auth.py
"""

import getpass
import json
import secrets
import time
import urllib.parse
import urllib.request
import webbrowser
from http.server import BaseHTTPRequestHandler, HTTPServer

PORT = 8722
REDIRECT = f"http://localhost:{PORT}/exchange"
SCOPE = "read,activity:read_all"
TIMEOUT_S = 300  # give up if nobody finishes signing in


def main() -> None:
    client_id = input("Strava client ID: ").strip()
    client_secret = getpass.getpass("Strava client secret (hidden): ").strip()

    # Random value Strava echoes back; a redirect without it didn't come from this sign-in
    # (stops another page or local process from feeding in its own authorization code).
    state = secrets.token_urlsafe(24)
    auth_url = "https://www.strava.com/oauth/authorize?" + urllib.parse.urlencode(
        {
            "client_id": client_id,
            "state": state,
            "response_type": "code",
            "redirect_uri": REDIRECT,
            "approval_prompt": "force",
            "scope": SCOPE,
        }
    )

    result: dict = {}

    class Handler(BaseHTTPRequestHandler):
        def _reply(self, status: int, text: str) -> None:
            self.send_response(status)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.end_headers()
            self.wfile.write(text.encode())

        def do_GET(self) -> None:  # noqa: N802
            url = urllib.parse.urlparse(self.path)
            if url.path != "/exchange":
                self._reply(404, "Not found")  # favicon.ico and anything else
                return
            query = urllib.parse.parse_qs(url.query)
            if not secrets.compare_digest(query.get("state", [""])[0], state):
                self._reply(400, "This sign-in link didn't come from strava_auth.py. Ignored.")
                return
            result["code"] = query.get("code", [None])[0]
            result["scope"] = query.get("scope", [""])[0]
            result["error"] = query.get("error", [None])[0]
            self._reply(200, "Done. You can close this tab and go back to the terminal.")

        def log_message(self, *args) -> None:
            pass

    print("\nOpening Strava in your browser. Sign in as the runner and click Authorize.")
    print(f"If it doesn't open, visit:\n{auth_url}\n")
    webbrowser.open(auth_url)

    deadline = time.monotonic() + TIMEOUT_S
    with HTTPServer(("localhost", PORT), Handler) as server:
        server.timeout = 1
        while "code" not in result:
            if time.monotonic() > deadline:
                raise SystemExit("Timed out waiting for the Strava sign-in. Run it again.")
            server.handle_request()

    if result["error"] or not result["code"]:
        raise SystemExit(f"Strava didn't authorize: {result['error']}")
    scopes = set(result["scope"].split(","))
    if not scopes & {"activity:read", "activity:read_all"}:
        print("Warning: activity access was unticked, so the clock can't show the last run. "
              "Run this again and leave both boxes ticked.")
    elif "activity:read_all" not in scopes:
        print("Note: private activities weren't allowed, so private runs won't show up "
              "in the last-run line.")

    body = urllib.parse.urlencode(
        {
            "client_id": client_id,
            "client_secret": client_secret,
            "code": result["code"],
            "grant_type": "authorization_code",
        }
    ).encode()
    with urllib.request.urlopen("https://www.strava.com/oauth/token", data=body) as resp:
        token = json.load(resp)

    athlete = token.get("athlete", {})
    print(f"\nAuthorized for {athlete.get('firstname', '')} {athlete.get('lastname', '')}".rstrip())
    print("Refresh token (enter this on the clock's setup page):")
    print(token["refresh_token"])


if __name__ == "__main__":
    main()
