// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import android.content.ContentValues
import android.content.Context
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteOpenHelper

data class Take(val id: Long, val name: String, val saved: Long, val millis: Int, val lp: Boolean)
data class SavedSession(val id: Long, val name: String, val saved: Long, val a: Int, val b: Int)

/** One atomic insert per take. Only fetch the OXT blob when opening or exporting. */
class TapeLibrary(context: Context) : SQLiteOpenHelper(context, "tapes.db", null, 2) {
    override fun onCreate(db: SQLiteDatabase) {
        db.execSQL("""CREATE TABLE tapes (
            id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL, saved INTEGER NOT NULL,
            millis INTEGER NOT NULL, lp INTEGER NOT NULL, oxt BLOB NOT NULL)""")
        addSessions(db)
    }

    private fun addSessions(db: SQLiteDatabase) {
        db.execSQL("""CREATE TABLE sessions (
            id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL, saved INTEGER NOT NULL,
            a INTEGER NOT NULL, b INTEGER NOT NULL, oxs BLOB NOT NULL)""")
    }

    override fun onUpgrade(db: SQLiteDatabase, oldVersion: Int, newVersion: Int) {
        if (oldVersion < 2) addSessions(db)
    }

    fun sessions(): List<SavedSession> = readableDatabase.rawQuery(
        "SELECT id, name, saved, a, b FROM sessions ORDER BY id DESC", null
    ).use { cursor ->
        buildList {
            while (cursor.moveToNext()) add(SavedSession(cursor.getLong(0), cursor.getString(1),
                cursor.getLong(2), cursor.getInt(3), cursor.getInt(4)))
        }
    }

    fun session(id: Long): Session = readableDatabase.rawQuery(
        "SELECT oxs FROM sessions WHERE id = ?", arrayOf(id.toString())
    ).use { cursor ->
        check(cursor.moveToFirst()) { "Session no longer available." }
        Session.decode(cursor.getBlob(0))
    }

    fun saveSession(name: String, session: Session) {
        writableDatabase.insertOrThrow("sessions", null, ContentValues().apply {
            put("name", name)
            put("saved", System.currentTimeMillis())
            put("a", session.duration(0))
            put("b", session.duration(1))
            put("oxs", session.encode())
        })
    }

    fun renameSession(id: Long, name: String) {
        writableDatabase.update("sessions", ContentValues().apply { put("name", name) },
            "id = ?", arrayOf(id.toString()))
    }

    fun deleteSession(id: Long) {
        writableDatabase.delete("sessions", "id = ?", arrayOf(id.toString()))
    }

    fun list(): List<Take> = readableDatabase.rawQuery(
        "SELECT id, name, saved, millis, lp FROM tapes ORDER BY id DESC", null
    ).use { cursor ->
        buildList {
            while (cursor.moveToNext()) add(Take(cursor.getLong(0), cursor.getString(1),
                cursor.getLong(2), cursor.getInt(3), cursor.getInt(4) != 0))
        }
    }

    fun load(id: Long): Tape = readableDatabase.rawQuery(
        "SELECT oxt FROM tapes WHERE id = ?", arrayOf(id.toString())
    ).use { cursor ->
        check(cursor.moveToFirst()) { "This take is no longer in the library." }
        Tape.read(cursor.getBlob(0))
    }

    fun save(name: String, tape: Tape) {
        writableDatabase.insertOrThrow("tapes", null, ContentValues().apply {
            put("name", name)
            put("saved", System.currentTimeMillis())
            put("millis", kotlin.math.round(tape.seconds * 1000).toInt())
            put("lp", tape.lp)
            put("oxt", tape.bytes())
        })
    }

    fun rename(id: Long, name: String) {
        writableDatabase.update("tapes", ContentValues().apply { put("name", name) },
            "id = ?", arrayOf(id.toString()))
    }

    fun delete(id: Long) {
        writableDatabase.delete("tapes", "id = ?", arrayOf(id.toString()))
    }
}
