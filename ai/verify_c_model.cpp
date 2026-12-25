// Checks that the C inference gives the same class as Python on test_vectors.csv.
//   g++ -O2 -I../firmware/src/core verify_c_model.cpp ../firmware/src/core/tinyml.cpp -o verify && ./verify
#include <cstdio>
#include "tinyml.h"

int main() {
  FILE* f = fopen("test_vectors.csv", "r");
  if (!f) { puts("run train_model.py first"); return 1; }
  char header[128];
  if (!fgets(header, sizeof header, f)) return 1;
  float t, h, s; int expected, n = 0, same = 0;
  while (fscanf(f, "%f,%f,%f,%d", &t, &h, &s, &expected) == 4) {
    float p[NN_OUTPUTS_PUBLIC];
    n++;
    if (tinymlPredict(t, h, s, p) == expected) same++;
  }
  printf("C model matches Python on %d/%d test vectors\n", same, n);
  return same == n ? 0 : 1;
}
