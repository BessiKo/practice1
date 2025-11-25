#!/bin/bash

./interface -c localhost -s "schema.json" -q "INSERT INTO мультфильмы VALUES('Ну, погоди!', 'Геннадий Сокольский', '1969')"
./interface -c localhost -s "schema.json" -q "INSERT INTO мультфильмы VALUES('Ёжик в тумане', 'Юрий Норштейн', '1975')"
./interface -c localhost -s "schema.json" -q "INSERT INTO мультфильмы VALUES('Кот Леопольд', 'Аркадий Хайт', '1975')"
./interface -c localhost -s "schema.json" -q "INSERT INTO мультфильмы VALUES('Смешарики: Легенда о золотом драконе', 'Дмитрий Ловейко', '2015')"

./interface -c localhost -s "schema.json" -q "INSERT INTO зрители VALUES('Анна', 'Смирнова', 'Москва')"
./interface -c localhost -s "schema.json" -q "INSERT INTO зрители VALUES('Дмитрий', 'Козлов', 'Санкт-Петербург')"

./interface -c localhost -s "schema.json" -q "INSERT INTO просмотры VALUES('1', '1', '2025-11-10', '5')"
./interface -c localhost -s "schema.json" -q "INSERT INTO просмотры VALUES('2', '2', '2025-11-12', '4')"

./interface -c localhost -s "schema.json" -q "SELECT мультфильмы.название, зрители.фамилия, просмотры.оценка FROM мультфильмы, зрители, просмотры WHERE просмотры.id_мультфильма = мультфильмы.мультфильмы_pk AND просмотры.id_зрителя = зрители.зрители_pk"

./interface -c localhost -s "schema.json" -q "SELECT зрители.имя, просмотры.дата_просмотра FROM зрители, просмотры WHERE просмотры.id_зрителя = зрители.зрители_pk AND просмотры.id_мультфильма = '1'"

./interface -c localhost -s "schema.json" -q "SELECT мультфильмы.название, зрители.фамилия FROM мультфильмы, зрители"

./interface -c localhost -s "schema.json" -q "DELETE FROM мультфильмы WHERE мультфильмы.название = 'Ёжик в тумане'"
./interface -c localhost -s "schema.json" -q "DELETE FROM мультфильмы WHERE мультфильмы.название = 'Кот Леопольд'"

./interface -c localhost -s "schema.json" -q "VACUUM мультфильмы"