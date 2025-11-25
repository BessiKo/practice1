#pragma once

#include "array.h"
#include "dbmanager.h"
#include "filters.h"
#include "table.h"
#include <functional>
#include <nlohmann/json.hpp>
#include <string>

using json = nlohmann::json;

class SQLParser {
  private:
    json const schema;
    DBManager& dbm;

    static string trim(string str);
    static Array<string> split(const string& str, char delimiter);
    static Array<string> parseColumns(const string& colsStr);
    condition parseSingleCondition(const string& conditionStr) const;
    Array<Array<condition>> parseWhere(const string& whereClause) const;

  public:
    explicit SQLParser(const json& schemaJson, DBManager& dbm);

    void executeQuery(const string& query);
};