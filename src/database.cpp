#include "database.h"
#include <cstdio>
#include <iostream>


Database::Database() : db(nullptr) {}

Database::~Database() {
  if (db) {
    sqlite3_close(db);
  }
}

bool Database::init(const std::string &db_path) {
  int rc = sqlite3_open(db_path.c_str(), &db);
  if (rc) {
    std::cerr << "Can't open database: " << sqlite3_errmsg(db) << std::endl;
    return false;
  }

  const char *create_puzzles_table = "CREATE TABLE IF NOT EXISTS puzzles ("
                                     "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                                     "fen TEXT NOT NULL,"
                                     "mate_in INTEGER NOT NULL"
                                     ");";

  const char *create_variations_table =
      "CREATE TABLE IF NOT EXISTS variations ("
      "id INTEGER PRIMARY KEY AUTOINCREMENT,"
      "puzzle_id INTEGER NOT NULL,"
      "line_san TEXT NOT NULL,"
      "FOREIGN KEY(puzzle_id) REFERENCES puzzles(id)"
      ");";

  if (!execute_query(create_puzzles_table))
    return false;
  if (!execute_query(create_variations_table))
    return false;

  return true;
}

bool Database::execute_query(const std::string &query) {
  char *zErrMsg = 0;
  int rc = sqlite3_exec(db, query.c_str(), 0, 0, &zErrMsg);
  if (rc != SQLITE_OK) {
    std::cerr << "SQL error: " << zErrMsg << std::endl;
    sqlite3_free(zErrMsg);
    return false;
  }
  return true;
}

int64_t Database::insert_puzzle(const std::string &fen, int mate_in) {
  sqlite3_stmt *stmt;
  const char *sql = "INSERT INTO puzzles (fen, mate_in) VALUES (?, ?);";

  if (sqlite3_prepare_v2(db, sql, -1, &stmt, 0) != SQLITE_OK) {
    std::cerr << "Failed to prepare statement: " << sqlite3_errmsg(db)
              << std::endl;
    return -1;
  }

  sqlite3_bind_text(stmt, 1, fen.c_str(), -1, SQLITE_STATIC);
  sqlite3_bind_int(stmt, 2, mate_in);

  if (sqlite3_step(stmt) != SQLITE_DONE) {
    std::cerr << "Failed to execute statement: " << sqlite3_errmsg(db)
              << std::endl;
    sqlite3_finalize(stmt);
    return -1;
  }

  sqlite3_finalize(stmt);
  return sqlite3_last_insert_rowid(db);
}

bool Database::insert_variation(int64_t puzzle_id,
                                const std::string &line_san) {
  sqlite3_stmt *stmt;
  const char *sql =
      "INSERT INTO variations (puzzle_id, line_san) VALUES (?, ?);";

  if (sqlite3_prepare_v2(db, sql, -1, &stmt, 0) != SQLITE_OK) {
    std::cerr << "Failed to prepare statement: " << sqlite3_errmsg(db)
              << std::endl;
    return false;
  }

  sqlite3_bind_int64(stmt, 1, puzzle_id);
  sqlite3_bind_text(stmt, 2, line_san.c_str(), -1, SQLITE_STATIC);

  if (sqlite3_step(stmt) != SQLITE_DONE) {
    std::cerr << "Failed to execute statement: " << sqlite3_errmsg(db)
              << std::endl;
    sqlite3_finalize(stmt);
    return false;
  }

  sqlite3_finalize(stmt);
  return true;
}
