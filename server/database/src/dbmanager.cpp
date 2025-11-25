#include "dbmanager.h"
#include "filters.h"
#include "fsmanager.h"

#include <filesystem>
#include <fstream>
#include <sstream>

using namespace std;
using namespace filesystem;

DBManager::DBManager(const json& schema) {
    FSManager fsm;
    fsm.createDirectories(schema);
}

void DBManager::INSERT(Table& table, const Array<string>& line) {
    table.lock();
    // таблица, в которую добавляется строка
    // значения колонок
    if (line.size != table.columns.size - 1) {
        table.unlock();
        throw invalid_argument("INSERT: number of values does not match schema");
    }

    table.pk++;

    stringstream ss; // Формирование строки для записи в CSV
    ss << table.pk;
    for (size_t i = 0; i < line.size; ++i) {
        ss << "," << line.head[i];
    }
    ss << "\n";
    string newRow = ss.str();

    int fileNum;
    int rowStartOffset;

    if (table.numOfLines >= table.tupleLimit) {
        // Создаём новый файл
        table.lastFile++;
        table.numOfLines = 0;

        string newCsvPath = table.path + "/" + to_string(table.lastFile) + ".csv";
        ofstream csvOut(newCsvPath);
        if (!csvOut.is_open()) {
            table.unlock();
            throw runtime_error("Failed to create new CSV file: " + newCsvPath);
        }

        // Записываем заголовок
        csvOut << table.name << "_pk";
        for (size_t i = 0; i < table.columns.size; ++i) {
            csvOut << "," << table.columns.head[i];
        }
        csvOut << "\n";

        // Смещение начала первой строки — это длина заголовка (в байтах)
        string header = table.name + "_pk";
        for (size_t i = 0; i < table.columns.size; ++i) {
            header += "," + table.columns.head[i];
        }
        header += "\n";
        rowStartOffset = static_cast<int>(header.length());

        // Записываем строку
        csvOut << newRow;
        csvOut.close();

        table.lastOffset = rowStartOffset + static_cast<int>(newRow.length());
        fileNum = table.lastFile;

    } else {
        // Дописываем в существующий файл
        string currentCsv = table.path + "/" + to_string(table.lastFile) + ".csv";
        fstream file(currentCsv, ios::in | ios::out | ios::ate);
        if (!file.is_open()) {
            table.unlock();
            throw runtime_error("Failed to open CSV for writing: " + currentCsv);
        }

        // Позиция начала новой строки — это текущий lastOffset
        rowStartOffset = table.lastOffset;
        file.seekp(rowStartOffset);
        file << newRow;
        file.close();

        table.lastOffset += static_cast<int>(newRow.length());
        fileNum = table.lastFile;
    }

    table.numOfLines++;

    Array<string> lineWithPK;
    lineWithPK.pushBack(to_string(table.pk));

    for (const auto& l : line) {
        lineWithPK.pushBack(l);
    }

    table.updateIndex(lineWithPK, fileNum, rowStartOffset);
    table.unlock();
}

void DBManager::DELETE(Table& table, const Array<Array<condition>>& whereConditions) {
    table.lock();

    if (whereConditions.size == 0) {
        // DELETE без WHERE
        table.unlock();
        throw std::runtime_error("Full DELETE not supported (use WHERE)");
    }

    Array<Pair<int, int>> toDelete; // все уникальные (file, offset) для удаления

    // Обработка OR-блоков (внешний цикл)
    for (size_t blockIdx = 0; blockIdx < whereConditions.size; ++blockIdx) {
        const Array<condition>& block = whereConditions[blockIdx];

        // Проверяем, что все условия в блоке — для одной таблицы
        for (const condition& cond : block) {
            if (cond.isJoin || cond.leftTable != table.name) {
                table.unlock();
                throw std::runtime_error("Only single-table conditions in DELETE");
            }
        }

        // Найдём все кандидаты для этого AND-блока
        Array<Pair<int, int>> candidates;

        if (block.size == 0)
            continue;

        // Получаем по первому условию
        const condition& firstCond = block[0];
        int colIndex = -1;
        for (size_t i = 0; i < table.columns.size; ++i) { // Находим индекс колонки в таблице
            if (table.columns[i] == firstCond.leftColumn) {
                colIndex = static_cast<int>(i);
                break;
            }
        }
        if (colIndex == -1)
            continue;

        if (table.indexes[colIndex]->contains(
                firstCond.rightColumn)) { // читаем только строки, где col = value
            const Array<Pair<int, int>>& locs = table.indexes[colIndex]->get(firstCond.rightColumn);
            for (size_t i = 0; i < locs.size; ++i) {
                candidates.pushBack(locs[i]);
            }
        } else {
            // Нет совпадений по первому условию, блок пуст
            candidates = Array<Pair<int, int>>();
        }

        // Фильтруем кандидатов по остальным условиям в блоке
        Array<Pair<int, int>> validForBlock;
        for (size_t i = 0; i < candidates.size; ++i) {
            Pair<int, int> loc = candidates[i];
            string line = table.readRowByLocation(loc.first, loc.second);
            if (line.empty())
                continue;

            Array<string> rowValues = table.splitCSV(line);

            if (Filters::evaluateConditions(Array<Array<condition>>{block}, rowValues, table)) {
                validForBlock.pushBack(loc);
            }
        }

        // Добавляем в общий список (OR - объединение)
        for (size_t i = 0; i < validForBlock.size; ++i) {
            // проверка на дубликаты
            bool found = false;
            for (size_t j = 0; j < toDelete.size; ++j) {
                if (toDelete[j].first == validForBlock[i].first &&
                    toDelete[j].second == validForBlock[i].second) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                toDelete.pushBack(validForBlock[i]);
            }
        }
    }

    // удаляем все найденные строки из всех индексов
    for (size_t i = 0; i < toDelete.size; ++i) {
        int fileNum = toDelete[i].first;
        int offset = toDelete[i].second;

        string line = table.readRowByLocation(fileNum, offset);
        if (line.empty())
            continue;

        Array<string> rowValues = table.splitCSV(line);

        // Удаляем из всех индексов
        for (size_t j = 0; j < table.columns.size; ++j) {
            table.indexes[j]->remove(rowValues[j], Pair<int, int>{fileNum, offset});
        }
    }

    table.unlock();
}

void DBManager::VACUUM(Table& table) {
    table.lock();

    // Собираем все "живые" локации (fileNum, byteOffset) из индексов
    Set<string, Pair<int, int>> liveLocations;

    for (size_t i = 0; i < table.indexes.size;
         ++i) { // Проходим по всем индексам (по каждой колонке)
        Set<string, Pair<int, int>>* indexSet = table.indexes.head[i];

        for (size_t j = 0; j < indexSet->table.capacity;
             ++j) { // Для каждого занятого слота в индексе — получаем массив (file, offset)
            if (indexSet->state[j] == SlotState::OCCUPIED) {
                const Array<Pair<int, int>>& locations = indexSet->table[j].second;

                for (size_t k = 0; k < locations.size; ++k) {
                    const Pair<int, int>& loc = locations.head[k];
                    string key = to_string(loc.first) + ":" + to_string(loc.second);

                    if (!liveLocations.contains(key)) {
                        liveLocations.put(key, loc);
                    }
                }
            }
        }
    }

    // очищаем старые индексы
    for (size_t i = 0; i < table.indexes.size; ++i) {
        delete table.indexes.head[i];
        table.indexes.head[i] = new Set<string, Pair<int, int>>();
    }

    // Считываем данные для всех "живых" строк
    Array<Array<string>> allLiveRowsData; // [pk, col1, col2, ...]

    for (size_t j = 0; j < liveLocations.table.capacity; ++j) {
        if (liveLocations.state[j] == SlotState::OCCUPIED) {
            // Получаем первую локацию из массива значений
            const Pair<int, int>& loc = liveLocations.table[j].second.head[0];

            string rowStr = table.readRowByLocation(loc.first, loc.second);
            if (!rowStr.empty()) {
                allLiveRowsData.pushBack(table.splitCSV(rowStr));
            }
        }
    }

    // создания нового файла и записи заголовка
    auto setupNewFile = [&](int fileNum) {
        string filePath = table.path + "/" + to_string(fileNum) + ".csv";
        ofstream out(filePath);
        if (!out.is_open()) {
            table.unlock();
            throw std::runtime_error("Failed to create new CSV file during VACUUM: " + filePath);
        }

        // Запись заголовка
        string header = table.name + "_pk";
        for (size_t i = 0; i < table.columns.size; ++i) {
            header += "," + table.columns.head[i];
        }
        header += "\n";
        out << header;

        return std::make_pair(std::move(out), static_cast<int>(header.length()));
    };

    // Итерация по данным, запись в новые файлы и перестроение индексов

    int currentFileNum = 1;
    int currentNumOfLines = 0;
    int currentLastOffset = 0;

    // Открываем первый файл
    std::pair<std::ofstream, int> fileData = setupNewFile(currentFileNum);
    std::ofstream& currentOut = fileData.first;
    currentLastOffset = fileData.second;

    int totalLiveRows = allLiveRowsData.size;

    for (size_t i = 0; i < allLiveRowsData.size; ++i) {
        const Array<string>& rowData = allLiveRowsData.head[i]; // [pk, col1, col2, ...]

        // Форматирование строки данных (для записи в CSV)
        std::stringstream ss;
        ss << rowData.head[0]; // PK
        for (size_t j = 1; j < rowData.size; ++j) {
            ss << "," << rowData.head[j];
        }
        ss << "\n";
        std::string newRow = ss.str();

        // Проверка лимита: нужно ли создавать новый файл
        if (currentNumOfLines >= table.tupleLimit) {
            // Закрываем текущий файл
            currentOut.close();

            // Начинаем новый файл
            currentFileNum++;
            fileData = setupNewFile(currentFileNum);
            currentOut = std::move(fileData.first);
            currentLastOffset = fileData.second; // Смещение после нового заголовка
            currentNumOfLines = 0;
        }

        // Запись строки
        currentOut << newRow;

        // Получаем новое местоположение
        int newRowOffset = currentLastOffset;

        // Перестраиваем индексы по полной строке (включая PK)
        table.updateIndex(rowData, currentFileNum, newRowOffset);

        // Обновление счётчиков для текущего файла
        currentLastOffset += static_cast<int>(newRow.length());
        currentNumOfLines++;
    }

    // Закрываем последний файл
    currentOut.close();

    // Удаление старых файлов и обновление метаданных

    // Удаляем все файлы, которые находятся после последнего записанного
    for (int fileNum = currentFileNum + 1; fileNum <= table.lastFile; ++fileNum) {
        string oldPath = table.path + "/" + to_string(fileNum) + ".csv";
        remove(oldPath.c_str());
    }

    // Обновляем метаданные таблицы
    table.lastFile = currentFileNum;
    table.numOfLines = currentNumOfLines; // Количество строк в последнем файле
    table.lastOffset = currentLastOffset; // Смещение в последнем файле
    // PK не сбрасывается, так как мы сохранили его в данных строк

    std::cout << "VACUUM completed. Total live rows: " << totalLiveRows << " written across "
              << currentFileNum << " files.\n";
    table.unlock();
}

void DBManager::SELECT(const Array<string>& selectedColumns, Array<Table>& tables,
                       const Array<Array<condition>>& whereConditions) {
    for (auto& table : tables) {
        table.lock();
    }

    if (tables.size == 0) {
        for (auto& table : tables) {
            table.unlock();
        }
        return;
    }

    // Для каждой таблицы определяем, можно ли фильтровать по индексу
    struct TablePlan {
        Table* table = nullptr;
        Array<Pair<int, int>> candidateLocations; // файл и смещение для чтения
        bool useIndex = false;                    // используется ли фильтрация по индексу
        int filterColIndex = -1;                  // номер колонки для фильтрации
        string filterValue;                       // значение для поиска
    };

    Array<TablePlan> plans(tables.size);
    for (size_t ti = 0; ti < tables.size; ++ti) {
        Table& t = tables[ti];
        plans[ti].table = &t;

        // Ищем первое условие вида t.col = 'value'
        bool foundFilter = false;
        for (size_t blockIdx = 0; blockIdx < whereConditions.size && !foundFilter; ++blockIdx) {
            const Array<condition>& block = whereConditions[blockIdx];
            for (size_t ci = 0; ci < block.size; ++ci) {
                const condition& cond = block[ci];
                if (!cond.isJoin && cond.leftTable == t.name) {
                    // Нашли t.col = 'value'
                    for (size_t colIdx = 0; colIdx < t.columns.size; ++colIdx) {
                        if (t.columns[colIdx] == cond.leftColumn) {
                            // Удаляем кавычки, если есть
                            string val = cond.rightColumn;
                            if (val.size() >= 2 && val.front() == '\'' && val.back() == '\'') {
                                val = val.substr(1, val.size() - 2);
                            }
                            plans[ti].filterColIndex = static_cast<int>(colIdx);
                            plans[ti].filterValue = val;
                            plans[ti].useIndex = true;
                            foundFilter = true;
                            break;
                        }
                    }
                    if (foundFilter)
                        break;
                }
            }
        }

        if (plans[ti].useIndex) {
            // Используем индекс по filterColIndex
            Set<string, Pair<int, int>>& idx = *t.indexes[plans[ti].filterColIndex];
            if (idx.contains(plans[ti].filterValue)) {
                const Array<Pair<int, int>>& locs =
                    idx.get(plans[ti].filterValue);  // все (file, offset), где col = value
                plans[ti].candidateLocations = locs; // копируем локации
            }

        } else {
            // Нет фильтра — используем индекс по _pk (все живые строки)
            Set<string, Pair<int, int>>& pkIdx = *t.indexes[0];
            for (size_t slot = 0; slot < pkIdx.table.capacity; ++slot) {
                if (pkIdx.state[slot] == SlotState::OCCUPIED) {
                    const Array<Pair<int, int>>& locs = pkIdx.table[slot].second;
                    for (size_t i = 0; i < locs.size; ++i) {
                        plans[ti].candidateLocations.pushBack(locs[i]);
                    }
                }
            }
        }
    }

    // Рекурсивный перебор только по отфильтрованным строкам
    Array<Array<string>> resultRows;
    Array<Array<string>> currentRows(tables.size);

    std::function<void(size_t)> dfs = [&](size_t depth) {
        if (depth == tables.size) {
            bool match = false;
            if (whereConditions.size == 0) { // нет where
                match = true;
            } else if (tables.size == 1) { // одна таблица
                match =
                    Filters::evaluateConditions(whereConditions, currentRows[0], *plans[0].table);
            } else {
                match = Filters::evaluateConditionsN(whereConditions, currentRows, tables);
            }
            if (match) {
                Array<string> proj;
                Filters::buildProjection(selectedColumns, tables, currentRows,
                                         proj); // выбираем нужные колонки
                resultRows.pushBack(proj);
            }

            for (auto& table : tables) {
                table.unlock();
            }
            return;
        }

        TablePlan& plan = plans[depth];
        for (size_t i = 0; i < plan.candidateLocations.size; ++i) {
            Pair<int, int> loc = plan.candidateLocations[i];
            string line = plan.table->readRowByLocation(loc.first, loc.second);
            if (line.empty())
                continue;
            currentRows[depth] = plan.table->splitCSV(line);
            dfs(depth + 1);
        }
    };

    dfs(0);
    Filters::printResults(resultRows, selectedColumns);

    for (auto& table : tables) {
        table.unlock();
    }
}
