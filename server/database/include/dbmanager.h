#pragma once

#include "filters.h"
#include "table.h"
#include <iostream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

class DBManager {
  public:
    DBManager(const json& schema);

    void INSERT(Table& table, const Array<string>& line);

    void DELETE(Table& table, const Array<Array<condition>>& whereConditions);
    void VACUUM(Table& table);

    void SELECT(const Array<string>& selectedColumns, Array<Table>& tables,
                const Array<Array<condition>>& whereConditions);
};