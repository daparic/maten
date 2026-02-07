#ifndef DATABASE_H
#define DATABASE_H

#include <sqlite3.h>
#include <string>
#include <vector>


class Database {
public:
  Database();
  ~Database();

  bool init(const std::string &db_path);
  int64_t insert_puzzle(const std::string &fen, int mate_in);
  bool insert_variation(int64_t puzzle_id, const std::string &line_san);

private:
  sqlite3 *db;
  bool execute_query(const std::string &query);
};

#endif // DATABASE_H
