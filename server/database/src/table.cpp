#include "table.h"
#include "filters.h"
#include "fsmanager.h"
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace std;
namespace fs = std::filesystem;

// загрузка таблицы из файловой системы согласно схеме schema.json
Table::Table(const string& name, const json& schema) {
    this->name = name;

    this->path = fs::path(schema["name"].get<string>() + "/" + this->name);

    this->columns.pushBack(name + "_pk");
    for (auto& column : schema["structure"][name]) {
        this->columns.pushBack(column);
    }

    // Загрузка первичного ключа
    string pkPath = this->path + "/" + name + "_pk";
    ifstream pkIn(pkPath);
    if (pkIn.is_open()) {
        pkIn >> this->pk;
        pkIn.close();
    } else {
        this->pk = 0;
    }

    this->tupleLimit = schema["tuples_limit"];

    // Загрузка метаданных
    string metaPath = this->path + "/" + name + ".meta";
    this->lastFile = 0;
    this->lastOffset = 0;
    this->numOfLines = 0;

    ifstream metaIn(metaPath);
    if (metaIn.is_open()) {
        json metaJson;
        metaIn >> metaJson;
        metaIn.close();
        this->lastFile = metaJson.value("last_file", 0);
        this->lastOffset = metaJson.value("last_offset", 0);
        this->numOfLines = metaJson.value("num_of_lines", 0);
    }

    this->state = UNLOCKED;

    // Создание индексов
    // ля каждой колонки создаётся Set<string, Pair<int,int>>
    indexes = Array<Set<string, Pair<int, int>>*>(columns.size);
    for (size_t i = 0; i < indexes.capacity; ++i) {
        indexes.head[i] = new Set<string, Pair<int, int>>();
    }
    indexes.size = indexes.capacity;

    for (size_t i = 0; i < columns.size; i++) {
        filesystem::path indexPath(this->path + "/idx/" + to_string(i) + ".idx");
        fstream idxIn(indexPath, ios::in);

        json j = json::object();
        idxIn >> j;
        deserializeSet(j, *indexes.head[i]);
        idxIn.close();
    }
}

void Table::updateIndex(const Array<string>& rowValues, int fileNum, int offset) {
    for (size_t i = 0; i < columns.size; i++) {
        string key = rowValues.head[i];
        Pair<int, int> loc{fileNum, offset};
        indexes.head[i]->put(key, loc);
    }
}

Table::Table(const Table& other)
    : name(other.name), path(other.path), columns(other.columns), pk(other.pk),
      tupleLimit(other.tupleLimit), lastFile(other.lastFile), lastOffset(other.lastOffset),
      numOfLines(other.numOfLines), state(other.state),
      indexes(other.columns.size) // создаём новый массив указателей
{
    indexes.size = indexes.capacity;
    for (size_t i = 0; i < other.columns.size; ++i) {
        if (other.indexes.head[i] != nullptr) {
            indexes.head[i] = new Set<string, Pair<int, int>>(*other.indexes.head[i]);
        } else {
            indexes.head[i] = nullptr;
        }
    }
}

Table& Table::operator=(const Table& other) {
    if (this == &other) {
        return *this;
    }

    // Освобождаем текущие ресурсы
    for (size_t i = 0; i < columns.size; ++i) {
        delete indexes.head[i];
    }

    name = other.name;
    path = other.path;
    columns = other.columns;
    pk = other.pk;
    tupleLimit = other.tupleLimit;
    lastFile = other.lastFile;
    lastOffset = other.lastOffset;
    numOfLines = other.numOfLines;
    state = other.state;

    // Пересоздаём indexes
    indexes = Array<Set<string, Pair<int, int>>*>(columns.size);
    indexes.size = indexes.capacity;
    for (size_t i = 0; i < columns.size; ++i) {
        if (other.indexes.head[i] != nullptr) {
            indexes.head[i] = new Set<string, Pair<int, int>>(*other.indexes.head[i]);
        } else {
            indexes.head[i] = nullptr;
        }
    }

    return *this;
}

Table::~Table() {
    // Сохранение PK
    {
        ofstream pkOut(this->path + "/" + name + "_pk");
        if (pkOut.is_open()) {
            pkOut << pk;
            pkOut.close();
        }
    }

    // Сохранение метаданных
    {
        json metaJson;
        metaJson["last_file"] = lastFile;
        metaJson["last_offset"] = lastOffset;
        metaJson["num_of_lines"] = numOfLines;

        ofstream metaOut(this->path + "/" + name + ".meta");
        if (metaOut.is_open()) {
            metaOut << metaJson.dump(4);
            metaOut.close();
        }
    }

    // Сохранение индексов
    for (size_t i = 0; i < columns.size; ++i) {
        json j = serializeSet(*indexes[i]);

        fs::path p(this->path + "/idx/" + to_string(i) + ".idx");

        fstream out(p, ios::out);
        out << j.dump(4);
        out.close();

        delete indexes.head[i];
    }
}

// прочитать одну строку из CSV-файла по физической локации.
string Table::readRowByLocation(int fileNum, int byteOffset) {
    string path = this->path + "/" + to_string(fileNum) + ".csv";
    ifstream file(path, ios::in);
    if (!file.is_open())
        return "";

    file.seekg(byteOffset); // перемещает указатель
    string line;
    getline(file, line);
    file.close();
    return line;
}

// разбить CSV-строку на колонки по запятой
Array<string> Table::splitCSV(const string& row) {
    Array<string> parts;
    stringstream ss(row);
    string part;
    while (getline(ss, part, ',')) {
        parts.pushBack(part);
    }
    return parts;
}

void Table::updatePrimaryKey() {
    string path = this->path + "/" + name + "_pk";
    fstream pkOut(path, std::ios::out);
    pkOut << this->pk;
    pkOut.close();
}

void Table::lock() {
    string path = this->path + "/" + name + "_lock";
    fstream lock(path, std::ios::out);
    lock << LOCKED;
    lock.close();
}

void Table::unlock() {
    string path = this->path + "/" + name + "_lock";
    fstream lock(path, std::ios::out);
    lock << UNLOCKED;
    lock.close();
}

void Table::persistIndexes() {
    fs::path dir(this->path + "/idx");
    fs::create_directories(dir);
    for (size_t i = 0; i < columns.size; ++i) {
        json j = serializeSet(*indexes[i]);
        fs::path p(this->path + "/idx/" + to_string(i) + ".idx");
        fstream out(p, ios::out);
        out << j.dump(4);
        out.close();
    }
}