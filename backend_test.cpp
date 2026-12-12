// Tests the backend on its own, with no window: g++ -std=c++17 backend_test.cpp -o test && ./test
#include <iostream>
#include "backend.h"

int failures = 0;
void check(const char* what, bool ok) { std::cout << (ok ? "PASS  " : "FAIL  ") << what << '\n'; failures += !ok; }

int main() {
    demo();
    check("shortest route PC1 to PC7 costs 11", dijkstra(0).dist[6] == 11);
    check("BFS reaches all 7 devices", bfs(0).size() == 7);
    L[cable(2, 3)].up = false;
    check("route survives a failed cable (12)", dijkstra(0).dist[6] == 12);
    demo(); run("deny R5 PC1"); run("ping PC1 PC7");
    for (int i = 0; i < 1000 && flying; i++) step();
    check("blocking rule drops the packet", dropped == 1);
    demo(); analyse(0);
    check("spanning tree uses 6 cables", markLinks.size() == 6);
    demo(); analyse(1);
    check("finds 3 critical devices", markNodes.size() == 3);
    std::cout << (failures ? "Some tests failed.\n" : "All tests passed.\n");
    return failures;
}
