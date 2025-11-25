SRC = $(wildcard database/src/*.cpp)
OBJ = $(patsubst database/src/%.cpp, build/%.o, $(SRC)) build/interface.o

all: build interface

build:
	@mkdir -p build

rebuild: clean all

interface: $(OBJ)
	g++ $^ -o $@

build/%.o: database/src/%.cpp
	g++ -c $< -o $@ -Idatabase/include

build/interface.o: interface.cpp
	g++ -c $< -o $@ -Idatabase/include -pthread

clean:
	rm -rf build