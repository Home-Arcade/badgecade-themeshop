"""The shop's database (titles, items, consoles, purchases), written directly: no shop program is needed for it.

An SQLite file with the tables shopdeckdb_title, shopdeckdb_item and shopdeckdb_ownedticket (the names BadgeCade's shop has
always used). SHOP_DATABASE says where it is.

    with shop_db.open() as db:      # one transaction: all of it or nothing
        db.execute("UPDATE shopdeckdb_title SET public = 1 WHERE tid = ?", (tid,))
"""

from __future__ import annotations

import contextlib
import datetime
import os
import sqlite3
from pathlib import Path

DATABASE = Path(__file__).resolve().parent.parent / "shop.sqlite3"


def path() -> Path:
    return Path(os.environ.get("SHOP_DATABASE") or DATABASE)


@contextlib.contextmanager
def open(write: bool = True):
    # mode=rw: a wrong path is an error, never a new empty database
    db = sqlite3.connect(f"file:{path()}?mode={'rw' if write else 'ro'}", uri=True, timeout=30, isolation_level=None)
    try:
        db.row_factory = sqlite3.Row
        db.execute("PRAGMA foreign_keys = ON")
        db.execute("BEGIN IMMEDIATE" if write else "BEGIN")
        try:
            yield db
        except BaseException:
            db.execute("ROLLBACK")
            raise
        db.execute("COMMIT")
    finally:
        db.close()


def one(db, sql: str, *args):
    return db.execute(sql, args).fetchone()


def next_id(db, table: str) -> int:
    return one(db, f'SELECT coalesce(max(id), 0) + 1 FROM "shopdeckdb_{table}"')[0]


def insert(db, table: str, values: dict) -> int:
    """Add a row (with the next free id unless one is given); returns its id."""
    values = {"id": next_id(db, table), **values}
    db.execute(f'INSERT INTO "shopdeckdb_{table}" ({", ".join(chr(34) + k + chr(34) for k in values)}) '
               f'VALUES ({", ".join("?" * len(values))})', tuple(values.values()))
    return values["id"]


def update(db, table: str, row_id: int, values: dict) -> None:
    db.execute(f'UPDATE "shopdeckdb_{table}" SET {", ".join(chr(34) + k + chr(34) + " = ?" for k in values)} WHERE id = ?',
               (*values.values(), row_id))


def named(db, table: str, column: str, name: str) -> int:
    """The id of the publisher/genre with this name, added when new."""
    row = one(db, f'SELECT id FROM "shopdeckdb_{table}" WHERE "{column}" = ? ORDER BY id', name)
    return row["id"] if row else insert(db, table, {column: name})


def now() -> str:
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d %H:%M:%S.%f")
