import asyncio
import configparser
import contextlib
import functools
import hashlib
import http.cookies
import io
import json
import os
import pathlib
import platform
import re
import shlex
import shutil
import socket
import ssl
import stat
import sys
import tempfile
import time
import zipfile

import aiofiles
import aiohttp
import aiohttp_socks
import aiolimiter
import desktop_notifier
import imgui
import python_socks

from common.structs import (
    CounterContext,
    DdlFile,
    FileDownload,
    Game,
    MsgBox,
    OldGame,
    Os,
    ProxyType,
    Review,
    SearchResult,
    Status,
    Tag,
    TimelineEventType,
    Type,
)
from common import parser
from external import (
    async_thread,
    error,
)
from modules import (
    callbacks,
    db,
    globals,
    icons,
    msgbox,
    notification_proc,
    utils,
    webview,
)

user_agent = (
    f"F95Checker/{globals.version} "
    f"Python/{sys.version.split(' ')[0]} "
    f"aiohttp/{aiohttp.__version__}"
)

f95_domains = (
    f95_domain := "f95zone.to",
    f95_domain_com := "f95zone.com",
    f95_domain_ninja := "f95zone.ninja"
)
f95_host = "https://" + f95_domain
f95_check_login_fast    = f95_host + "/sam/latest_alpha/"
f95_login_page          = f95_host + "/login/"
f95_notif_endpoint      = f95_host + "/direct-messages/popup?_xfResponseType=json"
f95_alerts_page         = f95_host + "/account/alerts/"
f95_inbox_page          = f95_host + "/direct-messages/"
f95_threads_page        = f95_host + "/threads/"
f95_watched_new_page    = f95_host + "/watched/threads?tab=new&src=watched&hide_seen=0&page={page}"
f95_watched_games_page  = f95_host + "/watched/threads?tab=games&unread=0&page={page}"
f95_watched_other_page  = f95_host + "/watched/threads?tab=other&unread=0&page={page}"
f95_bookmark_new_page   = f95_host + "/watched/threads?tab=new&src=bookmarked&hide_seen=0&page={page}"
f95_bookmark_main_page = f95_host + "/watched/threads?tab=bookmarks&page={page}"
f95_latest_endpoint     = f95_host + "/sam/latest_alpha/latest_data.php?cmd={cmd}&cat={cat}&page={page}&{search}={query}&sort={sort}&rows={rows}&_={ts}"
f95_ddl_endpoint        = f95_host + "/sam/dddl.php"
f95_attachments_domains = (
    f95_attachments_domain := f"attachments.{f95_domain}",
    f95_attachments_domain_com := f"attachments.{f95_domain_com}",
    f95_attachments_domain_ninja := f"attachments.{f95_domain_ninja}",
)
f95_attachments_hosts = (
    f"https://{f95_attachments_domain}/",
    f"https://{f95_attachments_domain_com}/",
    f95_attachments_host_ninja := f"https://{f95_attachments_domain_ninja}/",
)
f95_not_forum_url_prefixes = (
    f95_host + "/sam/",
)
f95_login_error_messages = (
    b'<a href="/login/" data-xf-click="overlay">Log in or register now.</a>',
    b"<title>Log in | F95zone",
    b'<form action="/login/login" method="post" class="block"',
)
f95_ratelimit_forum_errors = (
    b'<body data-template="f95rl_paused">',
    b"<title>429 Too Many Requests</title>",
    b"<h1>429 Too Many Requests</h1>",
    b"<title>Error 429</title>",
    b"<title>DDoS-Guard</title>",
    b"<title>DDOS-GUARD</title>",
)
f95_cloudflare_captcha_messages = (
    b"(function(){window._cf_chl_opt = {",
    b"<title>Just a moment...</title>",
)
f95_temp_error_messages = (
    b'<div id="cf-error-details" class="p-0">',
    b"<b>504 - Gateway Timeout .</b>",
    b"<title>502 Bad Gateway</title>",
    b"<title>Error 502</title>",
    b"An unexpected error occurred. Please try again later.",
    b"An unexpected database error occurred. Please try again later.\n<!--",
    b"<!-- Connection refused -->",
    b"<!-- Too many connections -->",
    b"<p>Automated backups are currently executing. During this time, the site will be unavailable</p>",
    b"<title>F95Zone :: Maintenance</title>",
    b"<title>F95Zone :: Scheduled Maintenance</title>",
    b'<script src="https://static.f95zone.to/assets/SamF95/ErrorPage',
    b'<div class="blockMessage"><p>Please check back in 10 mins</p></div>',
)

api_host = os.environ.get("F95INDEXER_URL") or "https://api.f95checker.dev"
api_fast_check_url = api_host + "/fast?ids={ids}"
api_full_check_url = api_host + "/full/{id}?ts={ts}"
api_fast_check_max_ids = 10

app_update_stable_latest = "https://api.github.com/repos/WillyJL/F95Checker/releases/latest"
app_update_stable_changelog = "https://raw.githubusercontent.com/WillyJL/F95Checker/refs/tags/{tag_name}/CHANGELOG.md"
app_update_beta_runs = "https://api.github.com/repos/WillyJL/F95Checker/actions/workflows/build.yml/runs?status=success&per_page=1"
app_update_beta_artifacts = "https://api.github.com/repos/WillyJL/F95Checker/actions/runs/{run_id}/artifacts"
app_update_beta_download = "https://github.com/WillyJL/F95Checker/suites/{check_suite_id}/artifacts/{artifact_id}"
app_update_beta_changelog = "https://raw.githubusercontent.com/WillyJL/F95Checker/{head_sha}/CHANGELOG.md"
github_login_page = "https://github.com/login"


insecure_ssl_allowed_hosts = (
    f95_attachments_host_ninja,  # Invalid SSL cert but still works and is ran by F95zone
)

updating = False
session: aiohttp.ClientSession = None
ssl_context: ssl.SSLContext = None
temp_prefix = "F95Checker-Temp-"
f95_ratelimit_forum = aiolimiter.AsyncLimiter(max_rate=1, time_period=1)
f95_ratelimit_attachments = aiolimiter.AsyncLimiter(max_rate=2, time_period=1)
f95_ratelimit_sleeping = CounterContext()
fast_checks_sem: asyncio.Semaphore = None
full_checks_sem: asyncio.Semaphore = None
fast_checks_counter = 0
full_checks_counter = CounterContext()
images_counter = CounterContext()
downloads: dict[str, FileDownload] = {}


def make_session():
    global session
    old_session = session

    # Setup new HTTP session and proxy
    if globals.settings.proxy_type is ProxyType.Disabled:
        connector = aiohttp.TCPConnector(
            loop=async_thread.loop,
        )
    else:
        proxy_type = python_socks.ProxyType.HTTP
        match globals.settings.proxy_type:
            case ProxyType.SOCKS4: proxy_type = python_socks.ProxyType.SOCKS4
            case ProxyType.SOCKS5: proxy_type = python_socks.ProxyType.SOCKS5
            case ProxyType.HTTP: proxy_type = python_socks.ProxyType.HTTP
        connector = aiohttp_socks.ProxyConnector(
            proxy_type=proxy_type,
            host=globals.settings.proxy_host,
            port=globals.settings.proxy_port,
            username=globals.settings.proxy_username,
            password=globals.settings.proxy_password,
            loop=async_thread.loop,
        )

    # If we ever need to modify DNS results
    # async def resolve(self: aiohttp.DefaultResolver, host: str, port: int = 0, family: socket.AddressFamily = socket.AF_INET):
    #     hosts = await type(self).resolve(self, host, port, family)
    #     return hosts
    # connector._resolver.resolve = functools.partial(resolve, connector._resolver)

    session = aiohttp.ClientSession(
        loop=async_thread.loop,
        connector=connector,
        cookie_jar=aiohttp.DummyCookieJar(loop=async_thread.loop),
        headers={
            "User-Agent": user_agent,
        },
        max_line_size=256 * 1024,
        max_field_size=256 * 1024,
    )

    if old_session:
        async_thread.wait(old_session.close())


@contextlib.contextmanager
def setup():
    global ssl_context

    # Setup SSL context
    if globals.os is Os.Windows:
        # Python SSL module seems to import Windows CA certs fine by itself
        ca_paths = None
    elif globals.os is Os.Linux:
        ca_paths = (
            "/etc/ssl/certs/ca-certificates.crt",                 # Debian/Ubuntu/Gentoo etc.
            "/etc/pki/tls/certs/ca-bundle.crt",                   # Fedora/RHEL 6
            "/etc/ssl/ca-bundle.pem",                             # OpenSUSE
            "/etc/pki/tls/cacert.pem",                            # OpenELEC
            "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem",  # CentOS/RHEL 7
            "/etc/ssl/cert.pem",                                  # Alpine Linux
        )
    elif globals.os is Os.MacOS:
        ca_paths = (
            "/opt/homebrew/etc/ca-certificates/cert.pem",  # Homebrew
            "/usr/local/etc/openssl/cert.pem",  # Homebrew?
            "/opt/local/etc/openssl/cert.pem",  # MacPorts
            "/opt/local/share/curl/curl-ca-bundle.crt",  # MacPorts
            "/etc/ssl/cert.pem",  # Standard, maybe outdated?
        )
    if ca_paths:
        # Prefer system-provided CA certs
        for ca_path in ca_paths:
            if pathlib.Path(ca_path).is_file():
                break
        else:  # Did not break, so no system CA exists, fallback to certifi
            import certifi
            ca_path = certifi.where()
        ssl_context = ssl.create_default_context(cafile=ca_path)
    else:
        ssl_context = ssl.create_default_context()

    if globals.os is Os.Windows:
        # The Windows cert store can lag behind CA rotations.
        # OpenSSL does not fetch missing issuers via AIA,
        # so we add certifi's Mozilla bundle on top of the system store.
        # https://github.com/WillyJL/F95Checker/issues/330
        import certifi
        ssl_context.load_verify_locations(cadata=certifi.contents())

    make_session()

    try:
        yield
    finally:

        async_thread.wait(session.close())
        cleanup_temp_files()


async def check_host(domain: str):
    try:
        await async_thread.loop.run_in_executor(None, socket.gethostbyname, domain)
        return True
    except Exception:
        return False


def get_url_domain(url: str):
    return re.search(r"^https?://([^/]+)", url).group(1)


def is_f95zone_url(url: str):
    return bool(re.search(r"^https?://[^/]*\.?(" + r"|".join(re.escape(domain) for domain in f95_domains) + r")/", url))


def cookiedict(cookies: http.cookies.SimpleCookie):
    return {cookie.key: cookie.value for cookie in cookies.values()}


@contextlib.asynccontextmanager
async def request(method: str, url: str, read=True, cookies: dict = True, **kwargs):
    timeout = kwargs.pop("timeout", None)
    if not timeout:
        timeout = globals.settings.request_timeout
    headers = kwargs.pop("headers", None)
    if not headers:
        headers = {}
    attempts = kwargs.pop("attempts", None)
    if not attempts:
        attempts = globals.settings.max_retries + 1
    if cookies is True or cookies is None:
        cookies = globals.cookies
    elif cookies is False:
        cookies = {}
    is_forum_request = url.startswith(f95_host) and not url.startswith(f95_not_forum_url_prefixes)
    is_attachments_request = url.startswith(f95_attachments_hosts)
    if_ratelimit_request = is_forum_request or is_attachments_request
    ratelimit_retries = 10
    ratelimit_sleep = 0
    _can_ratelimit = lambda: if_ratelimit_request and ratelimit_retries > 1
    async def _do_ratelimit():
        nonlocal ratelimit_retries, ratelimit_sleep
        ratelimit_retries -= 1
        with f95_ratelimit_sleeping:
            ratelimit_sleep += 5
            await asyncio.sleep(ratelimit_sleep)
    if is_forum_request and (webview_user_agent := await webview.get_user_agent()):
        headers["User-Agent"] = webview_user_agent
    req_opts = dict(
        timeout=timeout,
        allow_redirects=True,
        max_redirects=None,
        ssl=ssl_context,
        cookies=cookies,
        headers=headers,
    )
    if url.startswith(insecure_ssl_allowed_hosts) or globals.settings.insecure_ssl:
        req_opts["ssl"] = False
    req_opts |= kwargs
    while attempts and ratelimit_retries:
        try:
            # Only ratelimit when connecting to F95zone
            if is_forum_request:
                maybe_ratelimit = f95_ratelimit_forum
            elif is_attachments_request:
                maybe_ratelimit = f95_ratelimit_attachments
            else:
                maybe_ratelimit = contextlib.nullcontext()
            if not if_ratelimit_request and url.startswith(f95_host):
                # Don't ratelimit before request, but allow detecting and retrying if ratelimit happens
                if_ratelimit_request = True
            async with maybe_ratelimit, session.request(
                method,
                url,
                **req_opts
            ) as req:
                if _can_ratelimit() and req.status == 429:
                    await _do_ratelimit()
                    continue
                if not read:
                    yield b"", req
                    break
                res = await req.read()
                if _can_ratelimit() and any(msg in res for msg in f95_ratelimit_forum_errors):
                    await _do_ratelimit()
                    continue
                if is_forum_request and any(msg in res for msg in f95_cloudflare_captcha_messages) and not globals.gui.hidden:
                    captcha_sem = asyncio.Semaphore(0)
                    captcha_accepted = False
                    captcha_solved = False
                    captcha_task = None
                    async def _captcha_cancel():
                        captcha_sem.release()
                    async def _captcha_solve():
                        nonlocal captcha_accepted, captcha_solved, captcha_task
                        captcha_accepted = True
                        captcha_sem.release()
                        try:
                            captcha_task = asyncio.create_task(cloudflare_captcha())
                            captcha_solved = await captcha_task
                        except asyncio.CancelledError:
                            pass
                        finally:
                            captcha_sem.release()
                    captcha_popup = utils.push_popup(
                        msgbox.msgbox, "Cloudflare captcha",
                        "F95Checker hit a Cloudflare captcha while connecting to F95zone.\n"
                        "\n"
                        "Click below to solve it in the integrated browser.\n"
                        "(This prompt will expire after 2 minutes)",
                        MsgBox.warn,
                        buttons={
                            f"{icons.cancel} Cancel": lambda: async_thread.run(_captcha_cancel()),
                            f"{icons.account_check_outline} Solve captcha": lambda: async_thread.run(_captcha_solve()),
                        }
                    )
                    if captcha_popup:
                        # Wait for user to respond to the popup
                        try:
                            async with asyncio.timeout(120):
                                await captcha_sem.acquire()
                        except TimeoutError:
                            captcha_popup.open = False
                        if captcha_accepted:
                            # Wait for captcha to be solved
                            try:
                                async with asyncio.timeout(120):
                                    await captcha_sem.acquire()
                            except TimeoutError:
                                captcha_task.cancel()
                            if captcha_solved:
                                # req_opts reference still points to globals.cookies, which is updated directly,
                                # no need to update cookies here manually after captcha is solved
                                continue
                    # If captcha popup couldn't be opened, or it timed out, or was declined, fallback to yielding the
                    # response and let the caller fail silently in raise_f95zone_error()
                yield res, req
            break
        except (aiohttp.ClientError, asyncio.TimeoutError) as exc:
            if globals.settings.ignore_semaphore_timeouts and isinstance(exc, OSError) and exc.errno == 121:
                continue
            attempts -= 1
            if not attempts:
                raise


async def fetch(method: str, url: str, **kwargs):
    async with request(method, url, **kwargs) as (res, _):
        return res


async def cloudflare_captcha():
    try:
        ret = False
        new_cookies = globals.cookies.copy()
        with await webview.start(
            "cookies", f95_host, "F95zone",
            title="F95Checker: Solve Cloudflare Captcha",
            size=(500, 720),
            pipe=True,
        ) as pipe:
            while True:
                data = await pipe.get_async()
                if data == "success":
                    ret = True
                    # Don't break here, webview closes automatically on success,
                    # no need to forcefully close it, just wait
                    continue
                (key, value) = data
                new_cookies[key] = value
        await asyncio.shield(db.update_cookies(new_cookies))
        return ret
    except Exception:
        raise msgbox.Exc(
            "Captcha window failure",
            "Something went wrong with the captcha window subprocess:\n"
            f"{error.text()}\n"
            "\n"
            "The console output might contain more information.\n"
            "Please submit a bug report on F95zone or GitHub including this file.",
            MsgBox.error,
            more=error.traceback()
        )


def raise_f95zone_error(res: bytes | dict, return_login=False):
    if isinstance(res, bytes):
        if b'<body data-template="error">' in res:
            try:
                html = parser.html(res)
                message = (
                    html.select_one(".p-body-pageContent .blockMessage")
                    .get_text()
                    .strip()
                )
            except Exception:
                message = None
            if message:
                raise msgbox.Exc(
                    "F95zone forum error",
                    "The F95zone Forum returned a temporary error with the following message:\n"
                    f"{message}",
                    MsgBox.error
                )
            else:
                raise msgbox.Exc(
                    "Forum error",
                    "The F95zone Forum returned a temporary error that could not be parsed.",
                    MsgBox.error,
                    more=str(res)
                )
        if any(msg in res for msg in f95_ratelimit_forum_errors):
            raise msgbox.Exc(
                "Rate limit",
                "F95zone servers are ratelimiting you,\n"
                "please try again later.",
                MsgBox.warn
            )
        if any(msg in res for msg in f95_cloudflare_captcha_messages):
            exc = msgbox.Exc(
                "Cloudflare captcha",
                "F95Checker hit a Cloudflare captcha while connecting to F95zone.\n"
                "\n"
                "Please try again.",
                MsgBox.warn
            )
            # User already got a popup in request() to solve the captcha directly, this is just to silently interrupt the caller
            if exc.popup:
                exc.popup.open = False
            raise exc
        if any(msg in res for msg in f95_temp_error_messages) or not res:
            raise msgbox.Exc(
                "Server downtime",
                "F95zone servers are currently unreachable,\n"
                "please retry in a few minutes.",
                MsgBox.warn
            )
        if any(msg in res for msg in f95_login_error_messages):
            if return_login:
                return False
            raise msgbox.Exc(
                "Login expired",
                "Your F95zone login session has expired,\n"
                "press try again to login.",
                MsgBox.warn
            )
        return True
    elif isinstance(res, dict):
        if res.get("status") == "error":
            more = json.dumps(res, indent=4)
            if msg := res.get("msg"):
                raise msgbox.Exc(
                    "F95zone API error",
                    "The F95zone API returned an 'error' status with the following message:\n"
                    f"{msg}",
                    MsgBox.error,
                    more=more
                )
            if errors := res.get("errors", []):
                if "Cookies are required to use this site. You must accept them to continue using the site." in errors:
                    if return_login:
                        return False
                    raise msgbox.Exc(
                        "Login expired",
                        "Your F95zone login session has expired,\n"
                        "press try again to login.",
                        MsgBox.warn
                    )
                raise msgbox.Exc(
                    "F95zone API error",
                    "The F95zone API returned an 'error' status with the following messages:\n"
                    " - " + "\n - ".join(errors),
                    MsgBox.error,
                    more=more
                )
            raise msgbox.Exc(
                "F95zone API error",
                "The F95zone API returned an 'error' status.",
                MsgBox.error,
                more=more
            )
        return True


def raise_api_error(res: bytes | dict):
    if isinstance(res, bytes):
        if any(msg in res for msg in (
            b'<div id="cf-error-details" class="p-0">',
        )) or not res:
            raise msgbox.Exc(
                "Server downtime",
                "The F95Checker Cache API is currently unreachable,\n"
                "please retry in a few minutes.",
                MsgBox.warn
            )
        return True
    elif isinstance(res, dict):
        return True


async def is_logged_in():
    res = await fetch("GET", f95_check_login_fast)
    raise_f95zone_error(res)
    return b'<pre>Sorry, you have to be <a href="/login">logged in</a> to access this page</a></pre>' not in res


async def login():
    try:
        ret = False
        new_cookies = globals.cookies.copy()
        with await webview.start(
            "cookies", f95_login_page,
            title="F95Checker: Login to F95zone",
            size=(500, 720),
            use_f95_cookies=True,
            pipe=True,
        ) as pipe:
            while True:
                (key, value) = await pipe.get_async()
                # A stale xf_user already in new_cookies must not end the loop
                if key == "xf_user" and value != new_cookies.get(key):
                    new_cookies[key] = value
                    ret = True
                    break
                new_cookies[key] = value
        await asyncio.shield(db.update_cookies(new_cookies))
        return ret
    except Exception:
        raise msgbox.Exc(
            "Login window failure",
            "Something went wrong with the login window subprocess:\n"
            f"{error.text()}\n"
            "\n"
            "The console output might contain more information.\n"
            "Please submit a bug report on F95zone or GitHub including this file.",
            MsgBox.error,
            more=error.traceback()
        )


async def assert_login():
    if not await is_logged_in():
        await login()
        if not await is_logged_in():
            return False
    return True


async def download_webpage(url: str):
    if not await assert_login():
        return
    res = await fetch("GET", url)
    html = parser.html(res)
    for elem in html.find_all():
        for key, value in elem.attrs.items():
            if isinstance(value, str) and value.startswith("/"):
                elem.attrs[key] = f95_host + value
    with tempfile.NamedTemporaryFile("wb", prefix=temp_prefix, suffix=".html", delete=False) as f:
        f.write(html.prettify(encoding="utf-8"))
    return pathlib.Path(f.name).as_uri()


async def download_image(url: str):
    with images_counter:
        while True:
            async def raise_for_status(res: aiohttp.ClientResponse):
                # Ignore redirects, mostly to avoid strain on forum servers due to failed signed URL checks on attachments servers
                if 300 <= res.status:
                    raise aiohttp.ClientResponseError(
                        res.request_info,
                        res.history,
                        status=res.status,
                        message=res.reason,
                        headers=res.headers,
                    )
            try:
                res = await fetch("GET", url, timeout=globals.settings.request_timeout * 4, allow_redirects=False, raise_for_status=raise_for_status)
            except aiohttp.ClientResponseError as exc:
                if exc.status < 400:
                    raise  # Not error status
                if url.startswith("https://i.imgur.com"):
                    url = "blocked"
                else:
                    url = "dead"
                res = b""
            except aiohttp.ClientConnectorError as exc:
                # Try alternative F95zone hosts (-1 because we're checking to then use the next link)
                changed_host = False
                for host_i in range(len(f95_attachments_hosts) - 1):
                    if url.startswith(f95_attachments_hosts[host_i]):
                        url = f95_attachments_hosts[host_i + 1] + url.removeprefix(f95_attachments_hosts[host_i])
                        changed_host = True
                        break
                if changed_host:
                    continue
                if not isinstance(exc.os_error, socket.gaierror):
                    raise  # Not a dead host
                if is_f95zone_url(url):
                    raise  # Not a foreign host, raise normal connection error message
                if (await check_host(f95_domain)) and not (await check_host(get_url_domain(url))):
                    # Link is actually dead
                    url = "dead"
                    res = b""
                else:
                    raise  # Foreign host might not actually be dead
            break  # Loop is only to retry with `continue`
    return res, url


def cleanup_temp_files():
    for item in pathlib.Path(tempfile.gettempdir()).glob(f"{temp_prefix}*"):
        try:
            item.unlink()
        except Exception:
            pass


def latest_updates_search_sanitize_query(query: str):
    redis_stopwords = (
        "a",
        "is",
        "the",
        "an",
        "and",
        "are",
        "as",
        "at",
        "be",
        "but",
        "by",
        "for",
        "if",
        "in",
        "into",
        "it",
        "no",
        "not",
        "of",
        "on",
        "or",
        "such",
        "that",
        "their",
        "then",
        "there",
        "these",
        "they",
        "this",
        "to",
        "was",
        "will",
        "with",
    )
    query = re.sub(r"’s |'s ", " ", query)
    query = query.encode("ascii", errors="replace").decode()
    query = re.sub(r"\.+ | \.+", " ", query)
    for char in "?&/':;-.+!~(),*":
        query = query.replace(char, " ")
    query = re.sub(r"\s+", " ", query).strip()
    words = query.split(" ")
    for stopword in redis_stopwords:
        for word in words.copy():
            if word.lower() == stopword:
                words.remove(word)
    query = ""
    while words:
        append = f"{' ' if query else ''}{words.pop(0)}"
        if len(query + append) > 30:
            append = append[: 30 - len(query)]
            if len(append) > 3 and append.strip().lower() not in redis_stopwords:
                query += append
            break
        query += append
    return query


async def latest_updates_search(category: str, search: str, query: str, do_login: bool, sort="likes", count=15, page=1):
    res = await fetch("GET", f95_latest_endpoint.format(
        cmd="list",
        cat=category,
        page=page,
        search=search,
        query=query,
        sort=sort,
        rows=count,
        ts=int(time.time()),
    ))
    raise_f95zone_error(res)
    res = json.loads(res)
    if res.get("status") == "error" and res.get("msg") == "You have to be logged in to see Latest Updates.":
        if do_login and await login():
            return await latest_updates_search(category, search, query, do_login, sort, count, page)
        return "Login to F95zone necessary, click Search to continue"
    raise_f95zone_error(res)
    results = []
    for result in res["msg"]["data"]:
        results.append(SearchResult(
            title=result["title"],
            creator=result["creator"],
            url=f95_threads_page + str(result["thread_id"]),
            id=int(result["thread_id"]),
        ))
    return results


def open_search_popup(query: str):
    results = None
    ran_query = query
    real_query = query
    categories = [
        "Games",
        "Comics",
        "Animations",
        "Assets",
        # Doesn't seem to work
        # "Mods",
    ]
    ran_category = category = 0
    searches = [
        "Title",
        "Creator",
    ]
    ran_search = search = 0
    def _f95zone_search_popup():
        nonlocal query, category, search

        imgui.set_next_item_width(globals.gui.scaled(115))
        changed, category = imgui.combo("###category", category, categories)
        if changed:
            async_thread.run(_f95zone_run_search())
        imgui.same_line()
        imgui.set_next_item_width(globals.gui.scaled(85))
        changed, search = imgui.combo("###search", search, searches)
        if changed:
            async_thread.run(_f95zone_run_search())
        imgui.same_line()
        imgui.set_next_item_width(-(imgui.calc_text_size(f"{icons.magnify} Search").x + 2 * imgui.style.frame_padding.x) - imgui.style.item_spacing.x)
        activated, query = imgui.input_text_with_hint(
            "###query",
            "Search threads...",
            query,
            flags=imgui.INPUT_TEXT_ENTER_RETURNS_TRUE
        )
        imgui.same_line()
        if imgui.button(f"{icons.magnify} Search") or activated:
            async_thread.run(_f95zone_run_search())

        if real_query != ran_query:
            imgui.text_disabled("Note: the real search query is different because Latest Updates struggles searching some words/symbols")
        if results and isinstance(results, list):
            imgui.text("Click on any of the results to add it, click Ok when you're finished.")
            imgui.text(f"Latest Updates search results for {searches[ran_search].lower()} '{real_query}' in {categories[ran_category].lower()} category:")
        else:
            imgui.text(f"Running F95zone search for {searches[ran_search].lower()} '{real_query}' in {categories[ran_category].lower()} category...")
            imgui.text("Status:")
            imgui.same_line()
            if results is None:
                imgui.text("Searching...")
            elif results == []:
                imgui.text("No results!")
            else:
                imgui.text(results)
            return
        imgui.text("\n")

        for result in results:
            # TODO: make this pretty and show more info from latest updates
            if result.id in globals.games:
                imgui.push_disabled()
            text = result.title
            if result.creator:
                text += f" [{result.creator}]"
            clicked = imgui.selectable(text, False, flags=imgui.SELECTABLE_DONT_CLOSE_POPUPS)[0]
            if result.id in globals.games:
                imgui.pop_disabled()
            if clicked:
                async_thread.run(callbacks.add_games(result))
    async def _f95zone_run_search(do_login=True):
        nonlocal results, ran_query, real_query, ran_category, ran_search
        results = None
        ran_query = query
        real_query = latest_updates_search_sanitize_query(ran_query)
        ran_category = category
        real_category = categories[ran_category].lower()
        ran_search = search
        real_search = searches[ran_search].lower()
        if real_search == "title":
            real_search = "search"
        results = await latest_updates_search(real_category, real_search, real_query, do_login)
    utils.push_popup(
        utils.popup, "F95zone thread search",
        _f95zone_search_popup,
        buttons=True,
        closable=True,
        outside=True
    )
    async_thread.run(_f95zone_run_search(do_login=False))


async def import_url_shortcut(file: str | pathlib.Path):
    parser = configparser.RawConfigParser()
    threads = []
    try:
        parser.read(file)
        threads += utils.extract_thread_matches(parser.get("InternetShortcut", "URL"))
    except Exception:
        pass
    if threads:
        await callbacks.add_games(*threads)
    else:
        utils.push_popup(
            msgbox.msgbox, "Invalid shortcut",
            "This shortcut file does not point to a valid thread to import!",
            MsgBox.warn
        )


async def import_browser_bookmarks(file: str | pathlib.Path):
    async with aiofiles.open(file, "rb") as f:
        raw = await f.read()
    html = parser.html(raw)
    threads = []
    for bookmark in html.find_all(lambda elem: "href" in getattr(elem, "attrs", "")):
        threads += utils.extract_thread_matches(bookmark.get("href"))
    if threads:
        await callbacks.add_games(*threads, force_summary=True)
    else:
        utils.push_popup(
            msgbox.msgbox, "No threads",
            "This bookmark file contains no valid threads to import!",
            MsgBox.warn
        )


async def import_f95_watched():
    globals.refresh_total = 1
    if not await assert_login():
        return
    globals.refresh_progress = 1
    threads = []
    for f95_watched_page in (
        f95_watched_new_page,
        f95_watched_games_page,
        f95_watched_other_page,
    ):
        page = 1
        while True:
            globals.refresh_total += 1
            res = await fetch("GET", f95_watched_page.format(page=page))
            raise_f95zone_error(res)
            html = parser.html(res)
            if f95_watched_page == f95_watched_new_page:
                rows = html.find(parser.is_class("p-body-pageContent")).find_all(parser.is_class("f95wg-row"))
                globals.refresh_progress += 1
                if not rows:
                    break
                page += 1
                for row in rows:
                    threads += utils.extract_thread_matches(row.find(parser.is_class("f95wg-row-title")).find("a").get("href"))
            else:
                rows = html.find(parser.is_class("p-body-pageContent")).find(parser.is_class("structItemContainer"))
                globals.refresh_progress += 1
                if not rows:
                    break
                page += 1
                for title in rows.find_all(parser.is_class("structItem-title")):
                    threads += utils.extract_thread_matches(title.get("uix-href"))
    if threads:
        await callbacks.add_games(*threads, force_summary=True)
    else:
        utils.push_popup(
            msgbox.msgbox, "No threads",
            "Your F95zone watched list contains no valid threads to import!",
            MsgBox.warn
        )


async def import_f95_bookmarks():
    globals.refresh_total = 1
    if not await assert_login():
        return
    globals.refresh_progress = 1
    threads = []
    for f95_bookmark_page in (
        f95_bookmark_new_page,
        f95_bookmark_main_page,
    ):
        page = 1
        while True:
            globals.refresh_total += 1
            res = await fetch("GET", f95_bookmark_page.format(page=page))
            raise_f95zone_error(res)
            html = parser.html(res)
            if f95_bookmark_page == f95_bookmark_new_page:
                rows = html.find(parser.is_class("p-body-pageContent")).find_all(parser.is_class("f95wg-row"))
                globals.refresh_progress += 1
                if not rows:
                    break
                page += 1
                for row in rows:
                    threads += utils.extract_thread_matches(row.find(parser.is_class("f95wg-row-title")).find("a").get("href"))
            else:
                rows = html.find(parser.is_class("p-body-pageContent")).find(parser.is_class("listPlain"))
                globals.refresh_progress += 1
                if not rows:
                    break
                page += 1
                for title in rows.find_all(parser.is_class("contentRow-title")):
                    threads += utils.extract_thread_matches(title.find("a").get("href"))
    if threads:
        await callbacks.add_games(*threads, force_summary=True)
    else:
        utils.push_popup(
            msgbox.msgbox, "No threads",
            "Your F95zone bookmark list contains no valid threads to import!",
            MsgBox.warn
        )


def last_check_before(before_version: str, checked_version: str):
    checked = (checked_version or "0").split(".")
    before = before_version.split(".")
    if len(before) > len(checked):
        checked += ["0" for _ in range(len(before) - len(checked))]
    elif len(checked) > len(before):
        before += ["0" for _ in range(len(checked) - len(before))]
    is_before = False
    for ch, bf in zip(checked, before):
        if ch == bf:
            continue  # Ignore this field if same on both versions
        is_before = int(ch) < int(bf)
        break  # If field is smaller then its before
    return is_before


async def fast_check(games: list[Game], full: bool, updates: dict[int, OldGame], api_errors: dict[int, str], missing_threads: list[int]):
    games = list(filter(lambda game: not game.custom, games))

    global fast_checks_counter
    fast_checks_counter += len(games)
    try:
        async with fast_checks_sem:
            res = None
            try:
                res = await fetch("GET", api_fast_check_url.format(ids=",".join(str(game.id) for game in games)), timeout=600, cookies=False)
                raise_api_error(res)
                last_changes = json.loads(res)
                raise_api_error(last_changes)
            except Exception as exc:
                if isinstance(exc, msgbox.Exc) or not res:
                    raise exc
                raise msgbox.Exc(
                    "Fast check error",
                    "Something went wrong checking some of your games:\n"
                    f"{error.text()}\n"
                    "\n"
                    "Click below to see the response body and traceback.\n"
                    "Please submit a bug report on F95zone or GitHub including these.",
                    MsgBox.error,
                    more=f"Response body:\n{str(res)[:10000]}\n\n{error.traceback()}",
                )
    finally:
        fast_checks_counter -= len(games)

    full_queue: list[tuple[Game, int]] = []
    for game in games:
        last_changed = last_changes.get(str(game.id), 0)
        assert last_changed > 0, "Invalid last_changed from fast check API"
        check_new_enums = False
        if globals.version != game.last_check_version:
            check_new_enums = (
                Tag.unknown in game.tags or
                game.type is Type.Unknown or
                game.status is Status.Unknown
            )

        this_full = full or (
            check_new_enums or
            game.status is Status.Unchecked or
            last_changed > game.last_full_check or
            (game.image.missing and (game.image_url.startswith("http") or not game.image_url)) or
            last_check_before("10.1.1", game.last_check_version)  # Switch away from HEAD requests, new version parsing
        )
        if not this_full:
            globals.refresh_progress += 1
            continue

        full_queue.append((game, last_changed))

    tasks: list[asyncio.Task] = []
    try:
        tasks = [asyncio.create_task(full_check(game, ts, updates, api_errors, missing_threads)) for game, ts in full_queue]
        await asyncio.gather(*tasks)
    except Exception:
        for task in tasks:
            task.cancel()
        raise


async def full_check(game: Game, last_changed: int, updates: dict[int, OldGame], api_errors: dict[int, str], missing_threads: list[int]):
    async with full_checks_counter, full_checks_sem:

        async with request("GET", api_full_check_url.format(id=game.id, ts=last_changed), timeout=globals.settings.request_timeout * 2, cookies=False) as (res, req):
            raise_api_error(res)
            thread = json.loads(res)
            raise_api_error(thread)
            url = f95_threads_page + str(game.id)

        api_error = thread.get("INDEX_ERROR")

        # If there is thread data, regardless of cache api errors, save it
        if "name" in thread:
            # Redis only allows string values, so API only gives str for simplicity
            try:
                thread["type"] = Type(int(thread["type"]))
            except ValueError:
                thread["type"] = Type.Unknown
            try:
                thread["status"] = Status(int(thread["status"]))
            except ValueError:
                thread["status"] = Status.Unknown
            thread["last_updated"] = int(thread["last_updated"])
            thread["score"] = float(thread["score"])
            thread["votes"] = int(thread["votes"])
            thread["tags"] = json.loads(thread["tags"])
            for i in range(len(thread["tags"])):
                try:
                    thread["tags"][i] = Tag(thread["tags"][i])
                except ValueError:
                    thread["tags"][i] = Tag.unknown
            thread["tags"] = tuple(thread["tags"])
            thread["unknown_tags"] = json.loads(thread["unknown_tags"])
            thread["previews_urls"] = json.loads(thread.get("previews_urls", "[]"))
            thread["downloads"] = json.loads(thread["downloads"])
            for _, links in thread["downloads"]:
                for link_i, link_pair in enumerate(links):
                    links[link_i] = tuple(link_pair)
            thread["downloads"] = tuple(thread["downloads"])
            thread["reviews_total"] = int(thread.get("reviews_total", "0"))
            thread["reviews"] = json.loads(thread.get("reviews", "[]"))
            thread["reviews"] = [Review(**{k: v for k, v in review.items() if k in Review.__dataclass_fields__}) for review in thread["reviews"]]

            old_name = game.name
            old_version = game.version
            old_status = game.status

            version = thread["version"]
            if not version:
                version = "N/A"

            if old_status is not Status.Unchecked:
                if game.developer != thread["developer"]:
                    game.add_timeline_event(TimelineEventType.ChangedDeveloper, game.developer, thread["developer"])

                if game.type != thread["type"]:
                    game.add_timeline_event(TimelineEventType.ChangedType, game.type.name, thread["type"].name)

                if game.tags != thread["tags"]:
                    if difference := [tag.text for tag in thread["tags"] if tag not in game.tags]:
                        game.add_timeline_event(TimelineEventType.TagsAdded, ", ".join(difference))
                    if difference := [tag.text for tag in game.tags if tag not in thread["tags"]]:
                        game.add_timeline_event(TimelineEventType.TagsRemoved, ", ".join(difference))

                if game.score != thread["score"]:
                    if game.score < thread["score"]:
                        game.add_timeline_event(TimelineEventType.ScoreIncreased, game.score, game.votes, thread["score"], thread["votes"])
                    else:
                        game.add_timeline_event(TimelineEventType.ScoreDecreased, game.score, game.votes, thread["score"], thread["votes"])

            breaking_name_parsing    = last_check_before("9.6.4",  game.last_check_version)  # Skip name change in update popup
            breaking_version_parsing = last_check_before("10.1.1", game.last_check_version)  # Skip update popup and keep installed/finished checkboxes
            breaking_keep_old_image  = last_check_before("9.0",    game.last_check_version)  # Keep existing image files

            last_full_check = last_changed
            last_check_version = globals.version

            # Skip update popup and don't reset finished/installed checkboxes if refreshing with braking changes
            finished = game.finished
            installed = game.installed
            updated = game.updated
            if breaking_version_parsing or old_status is Status.Unchecked:
                if old_version == finished:
                    finished = version  # Is breaking and was previously finished, mark again as finished
                if old_version == installed:
                    installed = version  # Is breaking and was previously installed, mark again as installed
                old_version = version  # Don't include version change in popup for simple parsing adjustments
            else:
                if version != old_version:
                    if not game.archived:
                        updated = True

            # Don't include name change in popup for simple parsing adjustments
            if breaking_name_parsing:
                old_name = thread["name"]

            fetch_image = game.image.missing
            if game.image_url != "custom" and not breaking_keep_old_image:
                fetch_image = fetch_image or (thread["image_url"] != game.image_url)

            unknown_tags_flag = game.unknown_tags_flag
            if len(thread["unknown_tags"]) > 0 and game.unknown_tags != thread["unknown_tags"]:
                unknown_tags_flag = True

            async def update_game():
                game.name = thread["name"]
                game.version = version
                game.developer = thread["developer"]
                game.type = thread["type"]
                game.status = thread["status"]
                game.url = url
                game.last_updated = thread["last_updated"]
                # If there was a cache api error, don't update full check timestamp, so it will be
                # retried and show the warning on next refresh until error is gone
                if not api_error:
                    game.last_full_check = last_full_check
                game.last_check_version = last_check_version
                game.score = thread["score"]
                game.votes = thread["votes"]
                game.finished = finished
                game.installed = installed
                game.updated = updated
                game.description = thread["description"]
                game.changelog = thread["changelog"]
                game.tags = thread["tags"]
                game.unknown_tags = thread["unknown_tags"]
                game.unknown_tags_flag = unknown_tags_flag
                if fetch_image:
                    game.image_url = thread["image_url"]
                game.previews_urls = thread["previews_urls"]
                game.downloads = thread["downloads"]
                game.reviews_total = thread["reviews_total"]
                game.reviews = thread["reviews"]

                changed_name = thread["name"] != old_name
                changed_status = thread["status"] != old_status
                changed_version = version != old_version

                if old_status is not Status.Unchecked:
                    if changed_name:
                        game.add_timeline_event(TimelineEventType.ChangedName, old_name, game.name)
                    if changed_status:
                        game.add_timeline_event(TimelineEventType.ChangedStatus, old_status.name, game.status.name)
                    if changed_version:
                        game.add_timeline_event(TimelineEventType.ChangedVersion, old_version, game.version)

                if not game.archived and old_status is not Status.Unchecked and (
                    changed_name or changed_status or changed_version
                ):
                    old_game = OldGame(
                        id=game.id,
                        name=old_name,
                        version=old_version,
                        status=old_status,
                    )
                    updates[game.id] = old_game

            if fetch_image and thread["image_url"] and thread["image_url"].startswith("http"):
                data, thread["image_url"] = await download_image(thread["image_url"])
                async def set_image_and_update_game():
                    await game.set_image_async(data)
                    await update_game()
                await asyncio.shield(set_image_and_update_game())
            else:
                await asyncio.shield(update_game())

        if api_error:
            if api_error == "THREAD_MISSING":
                if not game.archived:
                    missing_threads.append(game.id)
            else:
                api_errors[game.id] = api_error

        globals.refresh_progress += 1


async def check_notifs(standalone=True, retry=False):
    if standalone:
        globals.refresh_total = 1
        globals.refresh_progress = 0

    res = None
    try:
        res = await fetch("GET", f95_notif_endpoint)
        raise_f95zone_error(res)
        res = json.loads(res)
        if "visitor" not in res:
            if retry:
                raise msgbox.Exc(
                    "Notifs check error",
                    "The F95zone notification endpoint returned an unknown response",
                    MsgBox.error,
                    more=json.dumps(res, indent=4)
                )
            if not await assert_login():
                return
            return await check_notifs(retry=True)
        alerts = int(res["visitor"]["alerts_unviewed"].replace(",", "").replace(".", ""))
        inbox  = int(res["visitor"]["conversations_unread"].replace(",", "").replace(".", ""))
    except Exception as exc:
        if isinstance(exc, msgbox.Exc) or not res:
            raise exc
        raise msgbox.Exc(
            "Notifs check error",
            "Something went wrong checking your unread notifications:\n"
            f"{error.text()}\n"
            "\n"
            "Click below to see the response body and traceback.\n"
            "Please submit a bug report on F95zone or GitHub including these.",
            MsgBox.error,
            more=f"Response body:\n{str(res)[:10000]}\n\n{error.traceback()}",
        )
    globals.refresh_progress += 1
    for popup in globals.popup_stack.copy():
        if popup.func is msgbox.msgbox and popup.args[0] == "Notifications":
            globals.popup_stack.remove(popup)
            globals.popup_stack_changed = True
    if alerts != 0 and inbox != 0:
        msg = (
            f"You have {alerts + inbox} unread notifications!\n"
            f"({alerts} alert{'s' if alerts > 1 else ''} and {inbox} direct message{'s' if inbox > 1 else ''})"
        )
    elif alerts != 0 and inbox == 0:
        msg = f"You have {alerts} unread alert{'s' if alerts > 1 else ''}!"
    elif alerts == 0 and inbox != 0:
        msg = f"You have {inbox} unread direct message{'s' if inbox > 1 else ''}!"
    else:
        return
    popup = None
    def open_callback():
        popup.open = False
        if alerts > 0:
            callbacks.open_webpage(f95_alerts_page)
        if inbox > 0:
            callbacks.open_webpage(f95_inbox_page)
    buttons = {
        f"{icons.check} Yes": open_callback,
        f"{icons.cancel} No": None
    }
    popup = utils.push_popup(
        msgbox.msgbox, "Notifications",
        msg +
        "\n\n"
        f"Do you want to view {'them' if (alerts + inbox) > 1 else 'it'}?",
        MsgBox.info, buttons
    )
    if globals.gui.hidden or not globals.gui.focused:
        notification_proc.notify(
            title="Notifications",
            msg=msg,
            buttons=[
                desktop_notifier.Button(
                    title="Open in Browser",
                    on_pressed=open_callback,
                ),
            ]
        )


async def github_login():
    try:
        ret = False
        with await webview.start(
            "cookies", github_login_page,
            title="F95Checker: Login to GitHub",
            size=(500, 720),
            use_f95_cookies=False,
            pipe=True,
        ) as pipe:
            while True:
                (key, value) = await pipe.get_async()
                if key == "user_session":
                    globals.settings.github_token = value
                    ret = True
                    break
        await asyncio.shield(db.update_settings("github_token"))
        return ret
    except Exception:
        raise msgbox.Exc(
            "Login window failure",
            "Something went wrong with the login window subprocess:\n"
            f"{error.text()}\n"
            "\n"
            "The console output might contain more information.\n"
            "Please submit a bug report on F95zone or GitHub including this file.",
            MsgBox.error,
            more=error.traceback()
        )


async def check_updates():
    if (globals.self_path / ".git").is_dir():
        return  # Running from git repo, skip update
    res = None
    try:
        asset_url = None
        asset_name = None
        asset_size = None
        asset_type = "f95checker-" + (globals.os.name.lower() if globals.frozen else "source")
        if globals.frozen and globals.os is Os.MacOS:
            asset_type += "-arm64" if platform.machine().lower() == "arm64" else "-x64"
        asset_artifact = None

        if globals.settings.app_beta_updates:
            asset_type += "-artifact"
            res = await fetch("GET", app_update_beta_runs, headers={"Accept": "application/vnd.github+json"})
            res = json.loads(res)
            globals.last_update_check = time.time()
            run = res["workflow_runs"][0]
            latest_name = f"{run['run_number']}"
            update_available = run["run_number"] > globals.build_number
            if not update_available:
                return
            res = await fetch("GET", app_update_beta_artifacts.format(run_id=run["id"]), headers={"Accept": "application/vnd.github+json"})
            res = json.loads(res)
            for artifact in res["artifacts"]:
                if artifact["name"].lower().startswith(asset_type):
                    asset_url = app_update_beta_download.format(check_suite_id=run["check_suite_id"], artifact_id=artifact["id"])
                    asset_name = artifact["name"] + ".zip"
                    asset_size = artifact["size_in_bytes"]
                    break
            asset_artifact = True
            res = await fetch("GET", app_update_beta_changelog.format(head_sha=run["head_sha"]))
            changelog_full = res.decode()
        else:
            res = await fetch("GET", app_update_stable_latest, headers={"Accept": "application/vnd.github+json"})
            res = json.loads(res)
            globals.last_update_check = time.time()
            if "tag_name" not in res:
                utils.push_popup(
                    msgbox.msgbox, "Update check error",
                    "Failed to fetch latest F95Checker release information.\n"
                    "This might be a temporary issue.",
                    MsgBox.warn
                )
                return
            if res["prerelease"]:
                return  # Release is not ready yet
            latest_name = res["tag_name"]
            latest = latest_name.split(".")
            current = globals.version.split(".")
            if len(current) > len(latest):
                latest += ["0" for _ in range(len(current) - len(latest))]
            elif len(latest) > len(current):
                current += ["0" for _ in range(len(latest) - len(current))]
            update_available = not globals.release  # Allow updating from beta to full release
            for cur, lat in zip(current, latest):
                if cur == lat:
                    continue  # Ignore this field if same on both versions
                update_available = int(lat) > int(cur)
                break  # If field is bigger then its an update
            if not update_available:
                return
            for asset in res["assets"]:
                if asset["name"].lower().startswith(asset_type):
                    asset_url = asset["browser_download_url"]
                    asset_name = asset["name"]
                    asset_size = asset["size"]
                    break
            asset_artifact = False
            res = await fetch("GET", app_update_stable_changelog.format(tag_name=res["tag_name"]))
            changelog_full = res.decode()

        if not update_available or not asset_url or not asset_name or not asset_size:
            return

        changelog = ""
        for changes in ("\n" + changelog_full).split("\n## ")[1:]:  # Split by each version's title
            version, changes = changes.split("\n", 1)  # Split into version name and its changelog
            version = version.strip()
            changes = changes.strip()
            if globals.release and version == globals.version:
                break
            changelog += f"## {version}\n\n{changes}\n\n"
            if not globals.release and version == globals.version:
                break
        changelog = changelog.strip() + "\n"

    except Exception as exc:
        if isinstance(exc, msgbox.Exc) or not res:
            raise exc
        raise msgbox.Exc(
            "Update check error",
            "Something went wrong checking for F95Checker updates:\n"
            f"{error.text()}\n"
            "\n"
            "Click below to see the response body and traceback.\n"
            "Please submit a bug report on F95zone or GitHub including these.",
            MsgBox.error,
            more=f"Response body:\n{str(res)[:10000]}\n\n{error.traceback()}",
        )

    async def update_callback():
        progress = 0.0
        total = float(asset_size)
        cancel = False
        status = f"(1/3) Downloading {asset_name}..."
        fmt = "{ratio:.0%}"
        def popup_content():
            imgui.text(status)
            ratio = progress / total
            width = imgui.get_content_region_available_width()
            height = imgui.get_frame_height()
            imgui.progress_bar(ratio, (width, height))
            draw_list = imgui.get_window_draw_list()
            col = imgui.get_color_u32_rgba(1, 1, 1, 1)
            text = fmt.format(ratio=ratio, progress=progress)
            text_size = imgui.calc_text_size(text)
            screen_pos = imgui.get_cursor_screen_pos()
            text_x = screen_pos.x + (width - text_size.x) / 2
            text_y = screen_pos.y - (height + text_size.y) / 2 - imgui.style.item_spacing.y
            draw_list.add_text(text_x, text_y, col, text)
            imgui.text("(DON'T reopen manually after the update!)")
            imgui.text("(Allow it up to 3 minutes to finish up after)")
        def cancel_callback():
            nonlocal cancel
            cancel = True
        buttons = {
            f"{icons.cancel} Cancel": cancel_callback
        }
        utils.push_popup(
            utils.popup, "Updating F95Checker",
            popup_content,
            buttons=buttons,
            closable=False,
            outside=False
        )

        did_login = False
        if asset_artifact and not globals.settings.github_token:
            if not await github_login():
                fmt = "Login canceled"
                return
            did_login = True
        asset_data = io.BytesIO()
        for _ in range(2):
            req_opts = dict()
            if asset_artifact:
                req_opts["cookies"] = {
                    "user_session": globals.settings.github_token,
                }
            async with request("GET", asset_url, timeout=3600, read=False, **req_opts) as (_, req):
                if asset_artifact and req.status == 404:
                    # Exit the async with block to close the connection, then do the login
                    pass
                else:
                    async for chunk in req.content.iter_any():
                        if cancel:
                            return
                        if chunk:
                            progress += asset_data.write(chunk)
                        else:
                            break
                    break
            if did_login:
                fmt = "Login invalid"
                return
            else:
                if not await github_login():
                    fmt = "Login canceled"
                    return
                did_login = True
        progress = 0.0
        total = 1.0
        status = f"(2/3) Extracting {asset_name}..."
        if asset_artifact:
            with zipfile.ZipFile(asset_data) as arc:
                asset_data = io.BytesIO(arc.read(asset_name.replace("-Artifact", "")))
        asset_path = pathlib.Path(tempfile.TemporaryDirectory(prefix=asset_name[:asset_name.rfind(".")] + "-").name)
        with zipfile.ZipFile(asset_data) as arc:
            arc._ignore_invalid_names = True  # Fix path and link traversal in arc.extract()
            # Extract manually to create symlinks and apply permissions
            path = asset_path
            total = float(len(arc.filelist))
            for file in arc.filelist:
                if cancel:
                    shutil.rmtree(asset_path, ignore_errors=True)
                    return
                mode = file.external_attr >> 16
                if (mode & stat.S_IFLNK) == stat.S_IFLNK:
                    extracted = path / file.filename
                    if path.resolve() not in extracted.resolve().parents:
                        # Path traversal, ignore
                        progress += 1
                        continue
                    symlink = arc.read(file).decode()
                    if path.resolve() not in (extracted.resolve().parent / symlink).resolve().parents:
                        # Link traversal, ignore
                        progress += 1
                        continue
                    if extracted.exists():
                        extracted.unlink()
                    extracted.symlink_to(symlink)
                    try:
                        extracted.lchmod(mode)
                    except NotImplementedError:
                        pass
                else:
                    extracted = arc.extract(file, path)
                    if extracted and mode != 0:
                        extracted = pathlib.Path(extracted)
                        extracted.chmod(mode)
                progress += 1
        progress = 5.0
        total = 5.0
        status = "(3/3) Installing update in..."
        fmt = "{progress:.0f}s"
        for _ in range(500):
            if cancel:
                shutil.rmtree(asset_path, ignore_errors=True)
                return
            await asyncio.sleep(0.01)
            progress -= 0.01
        src = asset_path.absolute()
        dst = globals.self_path.absolute()
        if macos_app := (globals.frozen and globals.os is Os.MacOS):
            src = next(asset_path.glob("*.app")).absolute()  # F95Checker-123/F95Checker.app
            dst = globals.self_path.parent.parent.absolute()  # F95Checker.app/Contents/MacOS
        pid = os.getpid()
        if globals.os is Os.Windows:
            script = f"""\
try {{
    Write-Host "Waiting for F95Checker to quit..."
    try {{
        Wait-Process -Id {pid}
    }} catch {{
        Write-Host "F95Checker seems to have already quit"
    }}
    Write-Host "Sleeping 3 seconds..."
    Start-Sleep -Seconds 3
    Write-Host "Deleting old version files..."
    Get-ChildItem -Force -Recurse -Path "{dst}" | Select-Object -ExpandProperty FullName | Sort-Object -Property Length -Descending | Remove-Item -Force -Recurse
    Write-Host "Moving new version files..."
    Get-ChildItem -Force -Path "{src}" | Select-Object -ExpandProperty FullName | Move-Item -Force -Destination "{dst}"
    Write-Host "Sleeping 3 seconds..."
    Start-Sleep -Seconds 3
    Write-Host "Starting F95Checker..."
    & {globals.start_cmd}
}} catch {{
    Write-Host "An error occurred:`n" $_.InvocationInfo.PositionMessage "`n" $_
}}"""
            shell = [shutil.which("powershell")]
        else:
            for item in dst.iterdir():
                try:
                    if item.is_dir():
                        shutil.rmtree(item, ignore_errors=True)
                    else:
                        item.unlink()
                except Exception:
                    pass
            for item in src.iterdir():
                try:
                    shutil.move(item, dst)
                except Exception:
                    pass
            script = "\n".join([
                shlex.join(["echo", "Waiting for F95Checker to quit..."]),
                shlex.join(["tail", "--pid", str(pid), "-f", os.devnull] if globals.os is Os.Linux else ["lsof", "-p", str(pid), "+r", "1"]),
                shlex.join(["echo", "Sleeping 3 seconds..."]),
                shlex.join(["sleep", "3"]),
                shlex.join(["echo", "Starting F95Checker..."]),
                globals.start_cmd,
            ])
            shell = [shutil.which("bash") or shutil.which("zsh") or shutil.which("sh"), "-c"]
        if macos_app:
            shutil.rmtree(asset_path, ignore_errors=True)
        await asyncio.create_subprocess_exec(
            *shell, script,
            cwd=globals.self_path
        )
        globals.gui.close()

    def update_callback_wrapper():
        global updating
        updating = True
        def update_callback_done(_):
            global updating
            updating = False
        task = async_thread.run(update_callback())
        task.add_done_callback(update_callback_done)

    buttons = {
        f"{icons.check} Yes": update_callback_wrapper,
        f"{icons.cancel} No": None
    }
    for popup in globals.popup_stack.copy():
        if popup.func is msgbox.msgbox and popup.args[0] == "F95Checker update":
            globals.popup_stack.remove(popup)
            globals.popup_stack_changed = True
    if globals.frozen and globals.os is Os.MacOS:
        path = globals.self_path.parent.parent
    else:
        path = globals.self_path
    utils.push_popup(
        msgbox.msgbox, "F95Checker update",
        f"F95Checker has been updated to {'beta' if asset_artifact else 'version'} {latest_name} (you are on {globals.version_name}).\n"
        "UPDATING WILL DELETE EVERYTHING IN THIS FOLDER:\n"
        f"{path}\n"
        "Your user data (games, settings, login, ...) will not be affected.\n"
        "\n"
        "Do you want to update?\n"
        "(The app will restart automatically, DON'T reopen manually!)",
        MsgBox.info,
        buttons=buttons,
        more=changelog,
        bottom=True
    )
    if globals.gui.hidden or not globals.gui.focused:
        notification_proc.notify(
            title="F95Checker update",
            msg="F95Checker has received an update!",
        )


async def refresh(*games: Game, full=False, notifs=True, force_archived=False, force_completed=False):
    fast_queue: list[list[Game]] = [[]]
    for game in (games or globals.games.values()):
        if game.custom:
            continue
        if not games:
            if game.archived and not globals.settings.refresh_archived_games and not force_archived:
                continue
            if not game.image.missing:
                if game.status is Status.Completed and not globals.settings.refresh_completed_games and not force_completed:
                    continue
        if len(fast_queue[-1]) == api_fast_check_max_ids:
            fast_queue.append([])
        fast_queue[-1].append(game)

    notifs = notifs and globals.settings.check_notifs
    globals.refresh_progress += 1
    globals.refresh_total += sum(len(chunk) for chunk in fast_queue) + bool(notifs)
    updates: dict[int, OldGame] = {}
    api_errors: dict[int, str] = {}
    missing_threads: list[int] = []

    global fast_checks_sem, full_checks_sem, fast_checks_counter
    fast_checks_sem = asyncio.Semaphore(1)
    full_checks_sem = asyncio.Semaphore(globals.settings.max_connections)
    fast_checks_counter = 0
    tasks: list[asyncio.Task] = []
    try:
        tasks = [asyncio.create_task(fast_check(chunk, full, updates, api_errors, missing_threads)) for chunk in fast_queue]
        await asyncio.gather(*tasks)
    except Exception:
        for task in tasks:
            task.cancel()
        fast_checks_sem = None
        full_checks_sem = None
        fast_checks_counter = 0
        raise
    fast_checks_sem = None
    full_checks_sem = None
    fast_checks_counter = 0

    with globals.popup_stack_lock:
        # Close previous instances of these single-instance popups
        for popup in globals.popup_stack.copy():
            if popup.func in (
                type(globals.gui).draw_updates_popup,
                type(globals.gui).draw_api_errors_popup,
                type(globals.gui).draw_missing_threads_popup,
            ):
                globals.popup_stack.remove(popup)
                globals.popup_stack_changed = True

        if updates or globals.updates:
            if updates:
                # Merge with previous updates, eg in case of multiple refreshes in background
                globals.updates.update(updates)
                first = list(updates.keys())[0]
            else:
                first = list(globals.updates.keys())[0]
            globals.updates_sorted_ids = sorted(globals.updates.keys(), key=lambda id: globals.games[id].type.category.value)
            utils.push_popup(type(globals.gui).draw_updates_popup, globals.gui).uuid = "updates"
            if globals.gui.hidden or not globals.gui.focused:
                image = None
                if globals.settings.notifs_show_update_banner:
                    image_paths = list(filter(lambda f: f.suffix != ".zst", globals.images_path.glob(f"{first}.*")))
                    if image_paths:
                        image = desktop_notifier.Attachment(path=image_paths[0])
                count = len(globals.updates)
                notification_proc.notify(
                    title="Updates",
                    msg=f"{count} item{'' if count == 1 else 's'} in your library {'has' if count == 1 else 'have'} received updates!",
                    attachment=image,
                )

        # Don't merge with previous errors, we only care about latest ones,
        # previous errors might have disappeared since then
        globals.api_errors.clear()
        globals.missing_threads.clear()

        for id, api_error in api_errors.items():
            if api_error not in globals.api_errors:
                globals.api_errors[api_error] = set()
            globals.api_errors[api_error].add(id)
        if globals.api_errors:
            utils.push_popup(type(globals.gui).draw_api_errors_popup, globals.gui).uuid = "api_errors"

        globals.missing_threads.update(missing_threads)
        if globals.missing_threads:
            utils.push_popup(type(globals.gui).draw_missing_threads_popup, globals.gui).uuid = "missing_threads"

    if notifs:
        await check_notifs(standalone=False)

    if not games:
        globals.settings.last_successful_refresh.update(time.time())
        await db.update_settings("last_successful_refresh")


async def download_file(download: FileDownload):
    try:
        download.path.parent.mkdir(parents=True, exist_ok=True)
        async with aiofiles.open(download.path, "wb") as file:
            download.progress = 0
            download.total = None
            download.cancel = False
            download.error = None
            download.traceback = None
            download.state = download.State.Downloading
            download.start = time.time()

            can_resume = None
            while True:
                if can_resume and download.total:
                    headers = {"Range": f"bytes={download.progress}-{download.total}"}
                else:
                    headers = None

                async with request(
                    "GET", download.url,
                    cookies=download.cookies,
                    headers=headers,
                    timeout=3600 * 24,
                    read=False,
                ) as (_, req):
                    if can_resume is None:
                        can_resume = req.headers.get("Accept-Ranges") == "bytes"
                    if download.total is None:
                        download.total = req.content_length

                    try:
                        while True:
                            try:
                                rv = await asyncio.wait_for(req.content.readchunk(), timeout=0.25)
                                if rv == (b"", False):
                                    break
                                (chunk, _) = rv
                            except (asyncio.TimeoutError, TimeoutError):
                                chunk = None
                            if download.cancel:
                                download.error = "Interrupted by user"
                                return
                            if chunk:
                                download.progress += await file.write(chunk)
                                download.current = time.time()
                    except aiohttp.ClientPayloadError as exc:
                        if "ContentLengthError" in str(exc):
                            continue
                        raise
                break  # Loop is only to resume with `continue`

        if download.checksum:
            download.state = download.State.Verifying
            def _file_checksum_sync():
                with open(download.path, "rb") as file:
                    return hashlib.file_digest(file, download.checksum[0]).hexdigest()
            checksum = await asyncio.get_event_loop().run_in_executor(None, _file_checksum_sync)
            if checksum.lower() != download.checksum[1].lower():
                download.error = f"{download.checksum[0].upper()} checksum mismatch"
                return

        if globals.settings.downloads_extract and (archive_format := shutil._find_unpack_format(str(download.path))):
            download.state = download.State.Extracting
            download.extracted = download.path.with_suffix("")
            await asyncio.get_event_loop().run_in_executor(
                None,
                shutil.unpack_archive,
                download.path,
                download.extracted,
                archive_format,
            )

    except Exception:
        download.error = error.text()
        download.traceback = error.traceback()
    finally:
        download.state = download.State.Stopped


async def ddl_file_list(thread_id: int, retry=False):
    res = await fetch("POST", f95_ddl_endpoint, params={"raw": 1}, data={
        "thread_id": thread_id,
    })
    raise_f95zone_error(res)
    res = json.loads(res)
    if res["status"] == "error":
        if res["msg"] == "Not logged in" and not retry:
            if not await assert_login():
                return False
            return await ddl_file_list(thread_id, retry=True)
        if res["msg"] == "Not a donor":
            return "You don't have access to F95zone Donor DDL Service!"
    raise_f95zone_error(res)
    results = res["msg"]
    sections = results["files"]
    results["files"] = {}

    for section, files in sections.items():
        parsed = []
        for title, file in files.items():
            if not isinstance(file, dict):
                parsed.append(DdlFile(
                    thread_id=thread_id,
                    id="",
                    title=title,
                    filename=file,
                    size=0,
                    date="",
                    sha1="",
                ))
                continue
            parsed.append(DdlFile(
                thread_id=thread_id,
                id=file["file_id"],
                title=title,
                filename=file["filename"],
                size=int(file["size"]),
                date=file["date"],
                sha1=file["hash"],
            ))
        if match := re.match(r"\[SPOILER=(.+)\]", section):
            section = match.group(1)
        results["files"][section] = parsed
    return results


async def ddl_file_link(session_id: str, file: DdlFile):
    res = await fetch("POST", f95_ddl_endpoint, params={"raw": 1}, data={
        "thread_id": file.thread_id,
        "file": file.id,
        "session": session_id,
    })
    raise_f95zone_error(res)
    res = json.loads(res)
    raise_f95zone_error(res)
    link = res["msg"]["url"]
    cookies = res["msg"]["cookie"]
    return link, cookies


def open_ddl_popup(game: Game):
    results = None
    def _f95_ddl_popup():
        nonlocal results

        globals.gui.draw_game_downloads_header(game)

        if not isinstance(results, dict):
            imgui.text(f"Loading DDL file list for '{game.name}'...")
            imgui.text("Status:")
            imgui.same_line()
            if results is None:
                imgui.text("Loading...")
            elif results is False:
                return True
            else:
                imgui.text(results)
            return
        if not results["files"]:
            imgui.text("No DDL available for this item!")
            return

        if imgui.begin_table(
            "###ddl_results",
            column=4,
            flags=imgui.TABLE_NO_SAVED_SETTINGS | imgui.TABLE_NO_CLIP,
        ):
            imgui.table_setup_column("", imgui.TABLE_COLUMN_WIDTH_FIXED | imgui.TABLE_COLUMN_NO_CLIP)
            imgui.table_setup_column("", imgui.TABLE_COLUMN_WIDTH_STRETCH)
            for i, (ddl_section, ddl_files) in enumerate(results["files"].items()):
                imgui.table_next_row()
                imgui.table_next_column()
                imgui.spacing()
                imgui.push_font(imgui.fonts.bold)
                pos = imgui.get_cursor_screen_pos()
                imgui.selectable(f"###ddl_results_{i}", False, imgui.SELECTABLE_SPAN_ALL_COLUMNS | imgui.SELECTABLE_DONT_CLOSE_POPUPS)
                imgui.get_window_draw_list().add_text(*pos, imgui.get_color_u32_rgba(1, 1, 1, 1), ddl_section)
                imgui.pop_font()
                for ddl_file in ddl_files:
                    imgui.table_next_row()
                    imgui.table_next_column()
                    imgui.dummy(0, 0)
                    imgui.same_line(spacing=imgui.style.item_spacing.x / 2)
                    if not ddl_file.id:
                        imgui.push_disabled()
                        imgui.button(icons.open_in_new)
                        imgui.same_line()
                        imgui.button(icons.content_copy)
                        imgui.same_line()
                        imgui.button(icons.download_multiple)
                        imgui.table_next_column()
                        imgui.text(f"{ddl_file.title}: {ddl_file.filename}")
                        imgui.table_next_column()
                        imgui.text("N/A")
                        imgui.table_next_column()
                        imgui.text("N/A")
                        imgui.pop_disabled()
                        continue
                    if imgui.button(icons.open_in_new):
                        async def _open_ddl_link(session_id: str, file: DdlFile):
                            link, _ = await ddl_file_link(session_id, file)
                            callbacks.open_webpage(link)
                        async_thread.run(_open_ddl_link(results["session"], ddl_file))
                    globals.gui.draw_hover_text(f"Open download link in browser", text=None)
                    imgui.same_line()
                    if imgui.button(icons.content_copy):
                        async def _copy_ddl_link(session_id: str, file: DdlFile):
                            link, _ = await ddl_file_link(session_id, file)
                            callbacks.clipboard_copy(link)
                        async_thread.run(_copy_ddl_link(results["session"], ddl_file))
                    globals.gui.draw_hover_text(f"Copy download link to clipboard", text=None)
                    imgui.same_line()
                    if already_downloading := f"{game.id}/{ddl_file.filename}" in downloads:
                        imgui.push_disabled()
                    if imgui.button(icons.download_multiple):
                        async def _download_ddl_link(session_id: str, file: DdlFile):
                            download = FileDownload(file.filename, total=file.size, checksum=("sha1", file.sha1))
                            downloads_dir = globals.settings.downloads_dir.get(globals.os)
                            if downloads_dir:
                                downloads_dir = pathlib.Path(downloads_dir)
                            else:
                                downloads_dir = pathlib.Path.home() / "Downloads"
                            game_subdir = utils.clean_str(game.name)[:32]
                            download.path = downloads_dir / game_subdir / file.filename
                            download.path_nest_level = 1
                            download_id = f"{game.id}/{file.filename}"
                            try:
                                downloads[download_id] = download
                                download.url, download.cookies = await ddl_file_link(session_id, file)
                            except Exception:
                                del downloads[download_id]
                                raise
                            asyncio.create_task(download_file(download))
                        async_thread.run(_download_ddl_link(results["session"], ddl_file))
                    if already_downloading:
                        imgui.pop_disabled()
                        globals.gui.draw_hover_text(
                            "This file is currently downloading in F95Checker.\n"
                            "You can find it in the sidebar, below the settings.",
                            text=None,
                        )
                    else:
                        globals.gui.draw_hover_text(f"Start downloading in F95Checker", text=None)
                    imgui.table_next_column()
                    imgui.text(ddl_file.title)
                    imgui.same_line()
                    globals.gui.draw_hover_text(ddl_file.filename)
                    imgui.table_next_column()
                    imgui.text(ddl_file.size_display)
                    imgui.table_next_column()
                    imgui.push_font(imgui.fonts.mono)
                    imgui.text(ddl_file.date)
                    imgui.pop_font()
                    imgui.same_line()
                    imgui.set_cursor_pos_y(imgui.get_cursor_pos_y() - imgui.style.frame_padding.y)
                    imgui.selectable(
                        "", False,
                        flags=imgui.SELECTABLE_SPAN_ALL_COLUMNS | imgui.SELECTABLE_DONT_CLOSE_POPUPS,
                        height=imgui.get_frame_height()
                    )
                imgui.spacing()
                imgui.spacing()
            imgui.end_table()
    async def _ddl_load_files():
        nonlocal results
        results = await ddl_file_list(game.id)
    utils.push_popup(
        utils.popup, "F95zone Donor DDL",
        _f95_ddl_popup,
        buttons=True,
        closable=True,
        outside=True,
        footer="Thanks for supporting F95zone!"
    )
    async_thread.run(_ddl_load_files())
