#pragma once
#include <string>

// Texel tuning of the eval weights; writes src/eval_weights.h. Returns an exit code.
int run_tune(const std::string& data_path, int epochs);
