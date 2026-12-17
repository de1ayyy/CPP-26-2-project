#include "ai/type_guesser.h"

#include <cstddef>

namespace terdoc {
namespace {

std::string Percent(double probability) {
  return std::to_string(static_cast<int>(probability * 100.0 + 0.5)) + "%";
}

}  // namespace

TypeGuess DecideType(const Vector& probabilities,
                     const std::vector<std::string>& labels,
                     double threshold) {
  TypeGuess guess;
  if (probabilities.empty() || probabilities.size() != labels.size()) {
    return guess;
  }
  std::size_t best = 0;
  for (std::size_t i = 1; i < probabilities.size(); ++i) {
    if (probabilities[i] > probabilities[best]) best = i;
  }
  guess.first = labels[best];
  guess.first_probability = probabilities[best];
  guess.decided = probabilities[best] >= threshold;
  bool has_second = false;
  std::size_t second = 0;
  for (std::size_t i = 0; i < probabilities.size(); ++i) {
    if (i == best) continue;
    if (!has_second || probabilities[i] > probabilities[second]) {
      second = i;
      has_second = true;
    }
  }
  if (has_second) {
    guess.second = labels[second];
    guess.second_probability = probabilities[second];
  }
  return guess;
}

std::string DescribeType(const TypeGuess& guess) {
  if (guess.first.empty()) return "";
  if (guess.decided || guess.second.empty()) {
    return "유형 " + guess.first + " " + Percent(guess.first_probability);
  }
  return "유형 미정: " + guess.first + " " + Percent(guess.first_probability) +
         "·" + guess.second + " " + Percent(guess.second_probability);
}

bool TypeGuesser::Load(const std::string& path, std::string& error) {
  loaded_ = model_.Load(path, labels_, error);
  return loaded_;
}

TypeGuess TypeGuesser::Guess(const std::string& text) {
  if (!loaded_) return TypeGuess();
  return DecideType(model_.Probabilities(text), labels_);
}

TypeGuess TypeGuesser::Guess(const std::u32string& text) {
  if (!loaded_) return TypeGuess();
  return DecideType(model_.Probabilities(text), labels_);
}

}  // namespace terdoc
