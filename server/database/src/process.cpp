#include "dbmanager.h"
#include "sqlparser.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>

using json = nlohmann::json;

bool extractValue(const string& input, const string& flag, string& outValue) {
    size_t pos = input.find(flag);
    if (pos == string::npos)
        return false;

    size_t start = pos + flag.length();
    while (start < input.size() && isspace(static_cast<unsigned char>(input[start])))
        ++start;

    if (start >= input.size() || input[start] != '"')
        return false;

    size_t contentStart = start + 1;
    size_t contentEnd = input.find('"', contentStart);
    if (contentEnd == string::npos)
        return false;

    outValue = input.substr(contentStart, contentEnd - contentStart);
    return true;
}

string processQuery(const string& fullCommand) {
    string schemaFile;
    string query;

    if (!extractValue(fullCommand, "-s", schemaFile)) {
        return "Error: missing or malformed -s \"<schema>\"\n";
    }
    if (!extractValue(fullCommand, "-q", query)) {
        return "Error: missing or malformed -q \"<query>\"\n";
    }

    string trimmed = query;
    trimmed.erase(trimmed.begin(), find_if(trimmed.begin(), trimmed.end(),
                                           [](unsigned char c) { return !isspace(c); }));
    string lowerQuery = trimmed;
    transform(lowerQuery.begin(), lowerQuery.end(), lowerQuery.begin(), ::tolower);

    bool isSelect = lowerQuery.substr(0, 6) == "select";
    bool isInsert = lowerQuery.substr(0, 6) == "insert";
    bool isDelete = lowerQuery.substr(0, 6) == "delete";

    string tableName;
    if (isInsert || isDelete) {
        size_t pos = isInsert ? lowerQuery.find("into ") : lowerQuery.find("from ");
        if (pos != string::npos) {
            size_t start = pos + 5;
            while (start < trimmed.size() && isspace(trimmed[start]))
                ++start;
            size_t end = start;
            while (end < trimmed.size() && !isspace(trimmed[end]) && trimmed[end] != '(' &&
                   (isInsert || trimmed[end] != 'w'))
                ++end;
            if (end > start) {
                tableName = trimmed.substr(start, end - start);
            }
        }
    }

    ifstream schemaStream(schemaFile);
    if (!schemaStream.is_open()) {
        return "Error opening schema file: " + schemaFile + "\n";
    }

    json schema;
    try {
        schemaStream >> schema;
    } catch (const exception& e) {
        return "Error parsing schema JSON: " + string(e.what()) + "\n";
    }

    try {
        DBManager dbm(schema);
        SQLParser parser(schema, dbm);

        if (isSelect) {
            stringstream buffer;
            streambuf* old = cout.rdbuf(buffer.rdbuf());
            parser.executeQuery(query);
            cout.rdbuf(old);
            string result = buffer.str();
            return result.empty() ? "\n" : result;
        } else {
            parser.executeQuery(query);

            if (isInsert && !tableName.empty()) {
                size_t valuesPos = lowerQuery.find("values");
                if (valuesPos != string::npos) {
                    size_t open = query.find('(', valuesPos);
                    size_t close = query.rfind(')');
                    if (open != string::npos && close != string::npos && close > open) {
                        string values = query.substr(open, close - open + 1);
                        cerr << "[INSERT] into " << tableName << ": " << values << endl;
                    } else {
                        cerr << "[INSERT] into " << tableName << endl;
                    }
                } else {
                    cerr << "[INSERT] into " << tableName << endl;
                }
            } else if (isDelete && !tableName.empty()) {
                cerr << "[DELETE] from " << tableName << endl;
            }

            return "Success\n";
        }
    } catch (const exception& e) {
        return "Error executing query: " + string(e.what()) + "\n";
    }
}