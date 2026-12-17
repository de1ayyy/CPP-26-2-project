#include "ai/text_classifier.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <random>
#include <unordered_set>

#include "ai/random.h"
#include "ai/tokenizer.h"

namespace terdoc {
namespace {

constexpr char kModelMagic[8] = {'T', 'D', 'M', 'O', 'D', 'E', 'L', '1'};

std::string Trim(const std::string& text) {
  const std::size_t begin = text.find_first_not_of(" \t\r");
  if (begin == std::string::npos) return "";
  const std::size_t end = text.find_last_not_of(" \t\r");
  return text.substr(begin, end - begin + 1);
}

void WriteInt(std::ofstream& out, std::int32_t value) {
  out.write(reinterpret_cast<const char*>(&value), sizeof(value));
}

bool ReadInt(std::ifstream& in, std::int32_t& value) {
  return static_cast<bool>(
      in.read(reinterpret_cast<char*>(&value), sizeof(value)));
}

}  // namespace

bool LoadExamples(const std::string& path, std::vector<std::string>& labels,
                  std::vector<Example>& examples, std::string& error) {
  std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
  if (!in) {
    error = "파일을 열 수 없음: " + path;
    return false;
  }
  const bool fixed_labels = !labels.empty();
  std::string line;
  int line_number = 0;
  while (std::getline(in, line)) {
    ++line_number;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (Trim(line).empty() || line[0] == '#') continue;
    const std::size_t tab = line.find('\t');
    if (tab == std::string::npos) {
      error = path + ":" + std::to_string(line_number) + ": 탭으로 나뉘지 않음";
      return false;
    }
    const std::string label = Trim(line.substr(0, tab));
    const std::string text = Trim(line.substr(tab + 1));
    auto it = std::find(labels.begin(), labels.end(), label);
    if (it == labels.end()) {
      if (fixed_labels) {
        error = path + ":" + std::to_string(line_number) +
                ": 학습 데이터에 없는 유형: " + label;
        return false;
      }
      labels.push_back(label);
      it = labels.end() - 1;
    }
    examples.push_back({text, static_cast<int>(it - labels.begin())});
  }
  return true;
}

int HashingVectorizer::Bucket(const std::string& token) const {
  std::uint32_t hash = 2166136261u;  // FNV-1a 32비트
  for (unsigned char byte : token) {
    hash ^= byte;
    hash *= 16777619u;
  }
  return static_cast<int>(hash % static_cast<std::uint32_t>(buckets_));
}

Vector HashingVectorizer::Transform(const std::string& text) const {
  Vector features(buckets_, 0.0);
  ForEachToken(text, true, [&](const std::string& token) {
    features[Bucket(token)] += 1.0;
  });
  Normalize(features);
  return features;
}

Vector HashingVectorizer::Transform(const std::u32string& text) const {
  Vector features(buckets_, 0.0);
  ForEachToken(text, true, [&](const std::string& token) {
    features[Bucket(token)] += 1.0;
  });
  Normalize(features);
  return features;
}

void HashingVectorizer::Normalize(Vector& features) {
  const double norm = std::sqrt(
      std::inner_product(features.begin(), features.end(), features.begin(),
                         0.0));
  if (norm > 0.0) {
    for (double& x : features) x /= norm;
  }
}

int TextClassifier::Predict(const std::string& text) {
  const Vector probabilities = Probabilities(text);
  return static_cast<int>(
      std::max_element(probabilities.begin(), probabilities.end()) -
      probabilities.begin());
}

MlpClassifier::MlpClassifier(MlpOptions options)
    : options_(options), vectorizer_(options.buckets) {}

void MlpClassifier::Train(const std::vector<Example>& examples, int classes) {
  std::mt19937 random(options_.seed);
  net_ = NeuralNet();
  net_.Add(std::make_unique<Dense>(options_.buckets, options_.hidden, random));
  net_.Add(std::make_unique<ReLU>());
  net_.Add(std::make_unique<Dense>(options_.hidden, classes, random));
  loss_history_.clear();

  std::vector<Vector> features;
  for (const Example& example : examples) {
    features.push_back(vectorizer_.Transform(example.text));
  }
  AdamOptions adam;
  adam.learning_rate = options_.learning_rate;
  adam.weight_decay = options_.weight_decay;
  std::vector<std::size_t> order(examples.size());
  std::iota(order.begin(), order.end(), 0);
  for (int epoch = 0; epoch < options_.epochs; ++epoch) {
    Shuffle(order, random);  // 에폭마다 순서를 섞음 (운영체제와 상관없이 같음)
    double total_loss = 0.0;
    int in_batch = 0;
    for (std::size_t index : order) {
      total_loss += net_.Accumulate(features[index], examples[index].label);
      if (++in_batch == options_.batch_size) {
        net_.Step(adam, in_batch);
        in_batch = 0;
      }
    }
    if (in_batch > 0) net_.Step(adam, in_batch);
    loss_history_.push_back(examples.empty() ? 0.0
                                             : total_loss / examples.size());
  }
}

Vector MlpClassifier::Probabilities(const std::string& text) {
  if (net_.size() == 0) return {};
  return net_.Predict(vectorizer_.Transform(text));
}

Vector MlpClassifier::Probabilities(const std::u32string& text) {
  if (net_.size() == 0) return {};
  return net_.Predict(vectorizer_.Transform(text));
}

bool MlpClassifier::Save(const std::string& path,
                         const std::vector<std::string>& labels,
                         std::string& error) const {
  std::ofstream out(std::filesystem::u8path(path),
                    std::ios::binary | std::ios::trunc);
  if (!out) {
    error = "저장할 수 없는 경로임: " + path;
    return false;
  }
  out.write(kModelMagic, sizeof(kModelMagic));
  WriteInt(out, options_.buckets);
  WriteInt(out, static_cast<std::int32_t>(labels.size()));
  for (const std::string& label : labels) {
    WriteInt(out, static_cast<std::int32_t>(label.size()));
    out.write(label.data(), static_cast<std::streamsize>(label.size()));
  }
  net_.Save(out);
  out.close();
  if (!out) {
    error = "모델 파일을 쓰는 중 오류가 남: " + path;
    return false;
  }
  return true;
}

bool MlpClassifier::Load(const std::string& path,
                         std::vector<std::string>& labels,
                         std::string& error) {
  std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
  if (!in) {
    error = "모델 파일을 열 수 없음: " + path;
    return false;
  }
  char magic[sizeof(kModelMagic)] = {};
  std::int32_t buckets = 0;
  std::int32_t count = 0;
  if (!in.read(magic, sizeof(magic)) ||
      !std::equal(magic, magic + sizeof(magic), kModelMagic) ||
      !ReadInt(in, buckets) || !ReadInt(in, count) || buckets <= 0 ||
      count <= 0 || count > 256) {
    error = "터독터독 모델 파일이 아님: " + path;
    return false;
  }
  std::vector<std::string> names;
  for (std::int32_t i = 0; i < count; ++i) {
    std::int32_t size = 0;
    if (!ReadInt(in, size) || size < 0 || size > 256) {
      error = "모델 파일이 손상됨: " + path;
      return false;
    }
    std::string name(static_cast<std::size_t>(size), '\0');
    if (size > 0 && !in.read(&name[0], size)) {
      error = "모델 파일이 손상됨: " + path;
      return false;
    }
    names.push_back(name);
  }
  NeuralNet net;
  if (!net.Load(in)) {
    error = "모델 파일이 손상됨: " + path;
    return false;
  }
  options_.buckets = buckets;
  vectorizer_ = HashingVectorizer(buckets);
  net_ = std::move(net);
  labels = names;
  return true;
}

void NaiveBayesClassifier::Train(const std::vector<Example>& examples,
                                 int classes) {
  log_prior_.assign(classes, 0.0);
  counts_.assign(classes, {});
  totals_.assign(classes, 0);
  std::vector<int> documents(classes, 0);
  std::unordered_set<std::string> vocabulary;
  for (const Example& example : examples) {
    ++documents[example.label];
    for (const std::string& token : Tokenize(example.text, true)) {
      ++counts_[example.label][token];
      ++totals_[example.label];
      vocabulary.insert(token);
    }
  }
  vocabulary_size_ = vocabulary.size();
  for (int c = 0; c < classes; ++c) {
    // 예제가 없는 유형도 log(0)이 되지 않도록 1을 더함
    log_prior_[c] = std::log((documents[c] + 1.0) /
                             (examples.size() + static_cast<double>(classes)));
  }
}

Vector NaiveBayesClassifier::Probabilities(const std::string& text) {
  const std::vector<std::string> tokens = Tokenize(text, true);
  Vector log_scores(log_prior_);
  for (std::size_t c = 0; c < log_scores.size(); ++c) {
    const double denominator =
        totals_[c] + alpha_ * static_cast<double>(vocabulary_size_);
    for (const std::string& token : tokens) {
      const auto it = counts_[c].find(token);
      const double count = it == counts_[c].end() ? 0.0 : it->second;
      log_scores[c] += std::log((count + alpha_) / denominator);
    }
  }
  return Softmax(log_scores);  // log 점수를 합이 1인 확률로 바꿈
}

}  // namespace terdoc
