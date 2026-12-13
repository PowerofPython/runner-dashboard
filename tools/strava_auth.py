#!/usr/bin/env python3
"""One-time Strava sign-in to get the refresh token the clock needs.

Run it on a computer with a browser, and have the runner sign in to *their own*
Strava account when the page opens. It prints the refresh token to type into the
clock's setup page. Uses only the Python standard library.

    python3 tools/strava_auth.py
"""

import getpass
import json
import urllib.parse
import urllib.request
import webbrowser
from http.server import BaseHTTPRequestHandler, HTTPServer

PORT = 8722
REDIRECT = f"http://localhost:{PORT}/exchange"
SCOPE = "read,activity:read_all"


def main() -> None:
    client_id = input("Strava client ID: ").strip()
    client_secret = getpass.getpass("Strava client secret (hidden): ").strip()

    auth_url = "https://www.strava.com/oauth/authorize?" + urllib.parse.urlencode(
        {
            "client_id": client_id,
            "response_type": "code",
            "redirect_uri": REDIRECT,
            "approval_prompt": "force",
            "scope": SCOPE,
        }
    )

    result: dict = {}

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self) -> None:  # noqa: N802
            query = urllib.parse.parse_qs(urllib.parse.urlparse(self.path).query)
            result["code"] = query.get("code", [None])[0]
            result["scope"] = query.get("scope", [""])[0]
            result["error"] = query.get("error", [None])[0]
            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.end_headers()
            self.wfile.write(b"Done. You can close this tab and go back to the terminal.")

        def log_message(self, *args) -> None:
            pass

    print("\nOpening Strava in your browser. Sign in as the runner and click Authorize.")
    print(f"If it doesn't open, visit:\n{auth_url}\n")
    webbrowser.open(auth_url)

    with HTTPServer(("localhost", PORT), Handler) as server:
        while "code" not in result:
            server.handle_request()

    if result["error"] or not result["code"]:
        raise SystemExit(f"Strava didn't authorize: {result['error']}")
    if "activity:read_all" not in result["scope"]:
        print("Warning: 'View data about your private activities' was unticked, "
              "so private runs won't show up in the last-run line.")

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
