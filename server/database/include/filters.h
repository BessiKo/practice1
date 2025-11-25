#pragma once

#include "array.h"
#include "table.h"
#include <string>

using std::string;

struct condition {
    string leftTable;
    string leftColumn;
    string rightTable;
    string rightColumn;
    bool isJoin;
};

struct ColumnInfo {
    string tableName;
    string columnName;
    int tableIndex;
    int colIndex;
};

class Filters {
  public:
    // Для одной таблицы
    static void buildProjection(const Array<string>& selectedColumns, const Table& table,
                                const Array<string>& row, Array<string>& resultRow);
    static bool evaluateConditions(const Array<Array<condition>>& whereConditions,
                                   const Array<string>& row1, const Table& t1);

    // Для n таблиц
    static void buildProjection(const Array<string>& selectedColumns, const Array<Table>& tables,
                                const Array<Array<string>>& rows, Array<string>& resultRow);

    static bool evaluateConditionsN(const Array<Array<condition>>& whereConditions,
                                    const Array<Array<string>>& rows, const Array<Table>& tables);

    static void printResults(const Array<Array<string>>& resultRows,
                             const Array<string>& selectedColumns);
};