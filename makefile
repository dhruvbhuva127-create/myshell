CXX=g++
CXXFLAGS=-Wall -Wextra -std=c++11

all: shell

shell: main.o
	$(CXX) $(CXXFLAGS) main.o -o shell

main.o: main.cpp
	$(CXX) $(CXXFLAGS) -c main.cpp

clean:
	rm -f main.o shell
