import asyncio
import contextlib
import datetime as dt
import logging
import time

import redis.asyncio as aredis

from common import (
    meta,
    parser,
)
from external import error
from indexer import (
    f95zone,
    scraper,
)

CACHE_TTL = dt.timedelta(days=7).total_seconds()
SHORT_TTL = dt.timedelta(days=2).total_seconds()
# Missing threads near the newest known id might get privated/unprivated often, so retry
# them about as often as their estimated age, assuming ~1000 new threads per week. Ids
# above it don't exist yet, so retry them around when they're expected to appear
THREAD_MISSING_RETRY_DELAY_PER_ID = dt.timedelta(weeks=1).total_seconds() / 1000
THREAD_MISSING_RETRY_DELAY_MIN = dt.timedelta(hours=1).total_seconds()
THREAD_MISSING_RETRY_DELAY_MAX = f95zone.ERROR_THREAD_MISSING.retry_delay
LAST_CHANGE_ELIGIBLE_FIELDS = (
    "name",
    "version",
    "developer",
    "type",
    "status",
    "last_updated",
    "score",
    "votes",
    "description",
    "changelog",
    "tags",
    "unknown_tags",
    "image_url",
    "previews_urls",
    "downloads",
    "reviews_total",
    "reviews",
    "INDEX_ERROR",
)

logger = logging.getLogger(__name__)
redis: aredis.Redis = None
locks_lock = asyncio.Lock()
locks: dict[asyncio.Lock] = {}
top_thread_id = 0

LAST_CACHED = "LAST_CACHED"
EXPIRE_TIME = "EXPIRE_TIME"
INDEX_ERROR = "INDEX_ERROR"
INTERNAL_KEYWORDS = (
    CACHED_WITH := "CACHED_WITH",
    LAST_CHANGE := "LAST_CHANGE",
    HASHED_META := "HASHED_META",
    ID_OVER_TOP := "ID_OVER_TOP",
)
NAME_FORMAT = "thread:{id}"


@contextlib.asynccontextmanager
async def lifespan():
    global redis
    redis = aredis.Redis(decode_responses=True)

    retries = 7
    while retries:
        retries -= 1
        try:
            await redis.ping()
            break
        except aredis.BusyLoadingError:
            if not retries:
                raise
            await asyncio.sleep(5)

    await _find_top_thread_id()

    try:
        yield
    finally:
        await redis.aclose()
        redis = None


async def _find_top_thread_id() -> None:
    name_prefix = NAME_FORMAT.format(id="")
    ids = [
        int(name.removeprefix(name_prefix))
        async for name in redis.scan_iter(NAME_FORMAT.format(id="*"), 10000, "hash")
    ]
    ids.sort(reverse=True)
    for i in range(0, len(ids), 1000):
        chunk = ids[i : i + 1000]
        pipe = redis.pipeline()
        for id in chunk:
            pipe.hget(NAME_FORMAT.format(id=id), INDEX_ERROR)
        for id, index_error in zip(chunk, await pipe.execute()):
            if not index_error:
                update_top_thread_id(id)
                return


def update_top_thread_id(id: int) -> None:
    global top_thread_id
    if id > top_thread_id:
        top_thread_id = id
        logger.info(f"New top thread id {top_thread_id}")


def _missing_retry_delay(id: int) -> int:
    if not top_thread_id:
        return THREAD_MISSING_RETRY_DELAY_MIN
    id_distance = abs(top_thread_id - id)
    return min(
        max(
            id_distance * THREAD_MISSING_RETRY_DELAY_PER_ID,
            THREAD_MISSING_RETRY_DELAY_MIN,
        ),
        THREAD_MISSING_RETRY_DELAY_MAX,
    )


# https://stackoverflow.com/a/67057328
@contextlib.asynccontextmanager
async def lock(id: int):
    async with locks_lock:
        if not locks.get(id):
            locks[id] = asyncio.Lock()
    async with locks[id]:
        yield
    async with locks_lock:
        if (lock := locks.get(id)) and not lock.locked() and not lock._waiters:
            del locks[id]


async def last_change(id: int) -> int:
    assert isinstance(id, int)
    name = NAME_FORMAT.format(id=id)
    logger.debug(f"Last change {name}")

    await _maybe_update_thread_cache(id, name)

    last_change = await redis.hget(name, LAST_CHANGE) or 0
    return int(last_change)


async def get_thread(id: int, allow_stale=False) -> dict[str, str]:
    assert isinstance(id, int)
    name = NAME_FORMAT.format(id=id)
    logger.debug(f"Get {name}")

    if not allow_stale:
        await _maybe_update_thread_cache(id, name)

    thread = await redis.hgetall(name)

    # Remove internal fields from response
    for key in INTERNAL_KEYWORDS:
        if key in thread:
            del thread[key]
    return thread


async def _is_thread_cache_outdated(id: int, name: str) -> bool:
    last_cached, expire_time, id_over_top = await redis.hmget(
        name, (LAST_CACHED, EXPIRE_TIME, ID_OVER_TOP)
    )
    if last_cached and not expire_time:
        expire_time = int(last_cached) + CACHE_TTL
    # Never cached or cache expired
    if not last_cached or time.time() >= int(expire_time):
        return True
    # Was missing because it didn't exist yet, but newer threads exist now
    return bool(id_over_top) and id < top_thread_id


async def _maybe_update_thread_cache(id: int, name: str) -> None:
    # Check without lock first to avoid bottlenecks
    if not await _is_thread_cache_outdated(id, name):
        return

    # If it might be outdated, check with lock to avoid multiple updates
    async with lock(id):
        if await _is_thread_cache_outdated(id, name):
            await _update_thread_cache(id, name)


async def _update_thread_cache(id: int, name: str) -> None:
    logger.info(f"Update cached {name}")

    try:
        result = await scraper.thread(id)
    except Exception:
        logger.error(f"Exception caching {name}: {error.text()}\n{error.traceback()}")
        result = f95zone.ERROR_INTERNAL_ERROR
    old_fields = await redis.hgetall(name)
    now = time.time()

    if isinstance(result, f95zone.IndexerError):
        # Something went wrong, keep cache and retry sooner/later
        new_fields = {
            INDEX_ERROR: result.error_flag,
            EXPIRE_TIME: int(now + result.retry_delay),
        }
        if result.error_flag == f95zone.ERROR_THREAD_MISSING.error_flag:
            new_fields[EXPIRE_TIME] = int(now + _missing_retry_delay(id))
            if id > top_thread_id:
                new_fields[ID_OVER_TOP] = 1
        if result.details:
            new_fields[INDEX_ERROR] += f": {result.details}"
        # Consider new error as a change
        if old_fields.get(INDEX_ERROR) != new_fields.get(INDEX_ERROR):
            new_fields[LAST_CHANGE] = int(now)
    else:
        update_top_thread_id(id)
        # F95zone responded, cache new thread data
        new_fields = {
            **result,
            INDEX_ERROR: "",
            EXPIRE_TIME: int(now + CACHE_TTL),
        }
        # Recache more often if using thread_version
        if "thread_version" in new_fields:
            del new_fields["thread_version"]
            new_fields[EXPIRE_TIME] = int(now + SHORT_TTL)
        # Special treatment for the almighty sacred last updated date
        if (
            new_fields.get("version")
            and old_fields.get("version")
            and (new_fields["version"] != old_fields["version"])
        ):
            # Version changed, use today as last updated date
            new_fields["last_updated"] = str(parser.datestamp(now))
        elif old_fields.get("last_updated"):
            # Was previously cached and version didn't change, keep previous date
            new_fields["last_updated"] = old_fields["last_updated"]
        else:
            # Not previously cached, use date from thread / latest updates
            pass
        # Track last time that some meaningful data changed to tell clients to full check it
        if any(
            new_fields.get(key) != old_fields.get(key)
            for key in LAST_CHANGE_ELIGIBLE_FIELDS
        ):
            new_fields[LAST_CHANGE] = int(now)
            logger.info(f"Data for {name} changed")

    new_fields.setdefault(ID_OVER_TOP, "")
    new_fields[LAST_CACHED] = int(now)
    new_fields[CACHED_WITH] = meta.version
    if LAST_CHANGE not in old_fields and LAST_CHANGE not in new_fields:
        new_fields[LAST_CHANGE] = int(now)
    await redis.hmset(name, new_fields)
