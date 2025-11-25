#pragma once

#include "array.h"
#include "hash.h"
#include "pair.h"
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;
using namespace std;

enum LockState { UNLOCKED = 0, LOCKED = 1 };

struct Table {
    string name;
    Array<string> columns; // список колонок
    string path;

    int pk;
    int tupleLimit;

    int lastFile;
    int lastOffset; // смещение (в байтах) в последнем файле
    int numOfLines;

    LockState state = UNLOCKED;

    Array<Set<string, Pair<int, int>>*> indexes;

    Table() = default;
    Table(const Table& other);
    Table& operator=(const Table& other);
    Table(const string& name, const json& schema);

    void updateIndex(const Array<string>& rowValues, int fileNum, int offset);
    string readRowByLocation(int fileNum, int byteOffset);
    Array<string> splitCSV(const string& row);

    void updatePrimaryKey();
    void lock();
    void unlock();

    void logicallyDeleteRow(const Array<string>& rowValues, int fileNum, int offset);

    void persistIndexes();

    ~Table();
};