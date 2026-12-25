// core/tinyml.cpp - input -> standardise -> Dense(8, ReLU) -> Dense(3) -> softmax.
// Compiled only in the phase-2 build (ENABLE_TINYML), so phase 1 has no AI code at all.
#if defined(ENABLE_TINYML) || defined(TINYML_STANDALONE)
#include "tinyml.h"
#include <math.h>
#include "model_data.h"

static_assert(NN_OUTPUTS == NN_OUTPUTS_PUBLIC, "retrain: model must have 3 outputs");

const char* aiName(uint8_t c) {
  static const char* n[] = {"OK", "NEED_WATER", "NEED_AIR"};
  return c < NN_OUTPUTS ? n[c] : "UNKNOWN";
}

uint8_t tinymlPredict(float temp, float hum, float soil, float probs[NN_OUTPUTS_PUBLIC]) {
  float x[NN_INPUTS] = {temp, hum, soil};
  for (int i = 0; i < NN_INPUTS; i++) x[i] = (x[i] - NN_MEAN[i]) / NN_STD[i];

  float h[NN_HIDDEN];
  for (int j = 0; j < NN_HIDDEN; j++) {
    float acc = NN_B1[j];
    for (int i = 0; i < NN_INPUTS; i++) acc += x[i] * NN_W1[i][j];
    h[j] = acc > 0.0f ? acc : 0.0f;                     // ReLU
  }
  float maxv = -1e30f;
  for (int k = 0; k < NN_OUTPUTS; k++) {
    float acc = NN_B2[k];
    for (int j = 0; j < NN_HIDDEN; j++) acc += h[j] * NN_W2[j][k];
    probs[k] = acc;
    if (acc > maxv) maxv = acc;
  }
  float sum = 0.0f;                                     // softmax
  for (int k = 0; k < NN_OUTPUTS; k++) { probs[k] = expf(probs[k] - maxv); sum += probs[k]; }
  uint8_t best = 0;
  for (int k = 0; k < NN_OUTPUTS; k++) { probs[k] /= sum; if (probs[k] > probs[best]) best = k; }
  return best;
}
#endif
