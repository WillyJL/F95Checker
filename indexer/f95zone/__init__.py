import asyncio
import contextlib
import dataclasses
import datetime as dt
import logging
import os
import re
import socket
import sys

import aiohttp
import aiolimiter

from f95zone import parser
from modules import meta

RATELIMIT = aiolimiter.AsyncLimiter(max_rate=1, time_period=0.25)
TIMEOUT = aiohttp.ClientTimeout(total=30, connect=30, sock_read=30, sock_connect=30)
LOGIN_ERROR_MESSAGES = (
    b'<a href="/login/" data-xf-click="overlay">Log in or register now.</a>',
    b"<title>Log in | F95zone",
    b'<form action="/login/login" method="post" class="block"',
)
RATELIMIT_FORUM_ERRORS = (
    b'<body data-template="f95rl_paused">',
    b"<title>429 Too Many Requests</title>",
    b"<h1>429 Too Many Requests</h1>",
    b"<title>Error 429</title>",
    b"<title>DDoS-Guard</title>",
    b"<title>DDOS-GUARD</title>",
)
RATELIMIT_API_ERRORS = (
    "You have been temporarily blocked because of a large amount of requests, please try again later",
)
CLOUDFLARE_CAPTCHA_MESSAGES = (
    b"(function(){window._cf_chl_opt = {",
    b"<title>Just a moment...</title>",
)
TEMP_ERROR_MESSAGES = (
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
THREAD_MISSING_MESSAGES = (
    "The requested thread could not be found.",
    "You do not have permission to view this page or perform this action.",
)

logger = logging.getLogger(__name__)
session: aiohttp.ClientSession = None
cookies: dict = None

HOST = "https://f95zone.to"
THREAD_URL = f"{HOST}/threads/{{thread}}"
BULK_VERSION_CHECK_URL = f"{HOST}/sam/checker.php?threads={{threads}}"
LATEST_UPDATES_SEARCH_URL = f"{HOST}/sam/latest_alpha/latest_data.php?cmd={{cmd}}&cat={{cat}}&page={{page}}&{{search}}={{query}}&sort={{sort}}&rows={{rows}}&_={{ts}}"
LATEST_UPDATES_URL = f"{HOST}/sam/latest_alpha/latest_data.php?cmd={{cmd}}&cat={{cat}}&page={{page}}&sort={{sort}}&rows={{rows}}&_={{ts}}"
LATEST_UPDATES_CATEGORIES = (
    "games",
    "comics",
    "animations",
    "assets",
    # Doesn't seem to work
    # "mods",
)


@dataclasses.dataclass(slots=True)
class IndexerError:
    error_flag: str
    retry_delay: int
    details: str = ""


ERROR_SESSION_LOGGED_OUT = IndexerError(
    "SESSION_LOGGED_OUT", dt.timedelta(minutes=15).total_seconds()
)
ERROR_F95ZONE_RATELIMIT = IndexerError(
    "F95ZONE_RATELIMIT", dt.timedelta(minutes=15).total_seconds()
)
ERROR_CLOUDFLARE_CAPTCHA = IndexerError(
    "CLOUDFLARE_CAPTCHA", dt.timedelta(minutes=15).total_seconds()
)
ERROR_F95ZONE_UNAVAILABLE = IndexerError(
    "F95ZONE_UNAVAILABLE", dt.timedelta(minutes=15).total_seconds()
)
ERROR_F95ZONE_ERROR = IndexerError(
    "F95ZONE_ERROR", dt.timedelta(minutes=15).total_seconds()
)
ERROR_THREAD_MISSING = IndexerError(
    "THREAD_MISSING", dt.timedelta(days=14).total_seconds()
)
ERROR_PARSING_FAILED = IndexerError(
    "PARSING_FAILED", dt.timedelta(hours=1).total_seconds()
)
ERROR_UNKNOWN_RESPONSE = IndexerError(
    "UNKNOWN_RESPONSE", dt.timedelta(hours=1).total_seconds()
)
ERROR_INTERNAL_ERROR = IndexerError(
    "INTERNAL_ERROR", dt.timedelta(hours=1).total_seconds()
)


@contextlib.asynccontextmanager
async def lifespan():
    global session, cookies

    async def on_request_redirect(
        session, ctx, params: aiohttp.TraceRequestRedirectParams
    ):
        logger.debug(
            f"Redirect: {params.response.status} {params.method} {params.url} -> {params.response.headers.get('Location')}"
        )

    trace_config = aiohttp.TraceConfig()
    trace_config.on_request_redirect.append(on_request_redirect)

    session = aiohttp.ClientSession(
        connector=aiohttp.TCPConnector(family=socket.AF_INET),
        cookie_jar=aiohttp.DummyCookieJar(),
        timeout=TIMEOUT,
        headers={
            "User-Agent": (
                f"F95Indexer/{meta.version} "
                f"Python/{sys.version.split(' ')[0]} "
                f"aiohttp/{aiohttp.__version__}"
            ),
        },
        trace_configs=[trace_config],
    )
    cookies = {
        "xf_user": os.environ.get("COOKIE_XF_USER"),
    }

    try:
        yield
    finally:
        await session.close()
        session = None


def check_error(
    res: bytes | dict | Exception, logger: logging.Logger
) -> IndexerError | None:
    if isinstance(res, bytes):
        if b'<body data-template="error">' in res:
            try:
                html = parser.html(res)
                message = (
                    html.select_one(".p-body-pageContent .blockMessage")
                    .get_text()
                    .strip()
                )
                if message in THREAD_MISSING_MESSAGES:
                    return ERROR_THREAD_MISSING
                else:
                    logger.error(f"F95zone Forum returned an error: {message}")
                    return dataclasses.replace(ERROR_F95ZONE_ERROR, details=message)
            except Exception:
                logger.error(
                    f"F95zone Forum returned an error that could not be parsed: {res}"
                )
                return ERROR_UNKNOWN_RESPONSE

        if any((msg in res) for msg in RATELIMIT_FORUM_ERRORS):
            logger.error("Hit F95zone Forum ratelimit")
            return ERROR_F95ZONE_RATELIMIT

        if any((msg in res) for msg in CLOUDFLARE_CAPTCHA_MESSAGES) or not res:
            logger.error("Hit Cloudflare Captcha")
            return ERROR_CLOUDFLARE_CAPTCHA

        if any((msg in res) for msg in TEMP_ERROR_MESSAGES) or not res:
            logger.warning("F95zone temporarily unreachable")
            return ERROR_F95ZONE_UNAVAILABLE

        if any((msg in res) for msg in LOGIN_ERROR_MESSAGES):
            logger.error("Logged out of F95zone")
            # TODO: maybe auto login, but xf_user cookie should be enough for a long time
            return ERROR_SESSION_LOGGED_OUT

    elif isinstance(res, dict):
        if res.get("status") == "error":
            message = res.get("msg")

            if any((msg == message) for msg in RATELIMIT_API_ERRORS):
                logger.error("Hit F95zone API ratelimit")
                return ERROR_F95ZONE_RATELIMIT

            if isinstance(message, str):
                logger.error(f"F95zone API returned an error: {message}")
                return dataclasses.replace(ERROR_F95ZONE_ERROR, details=message)
            else:
                logger.error(
                    f"F95zone API returned an error that could not be parsed: {res}"
                )
                return ERROR_UNKNOWN_RESPONSE

    elif isinstance(res, Exception):
        if isinstance(res, (asyncio.TimeoutError, aiohttp.ClientConnectionError)):
            logger.warning("F95zone temporarily unreachable")
            return ERROR_F95ZONE_UNAVAILABLE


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
