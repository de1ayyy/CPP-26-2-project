#include "ai/ai_commands.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <ostream>
#include <set>
#include <system_error>

#include "ai/metrics.h"
#include "ai/search_index.h"
#include "ai/text_classifier.h"
#include "ai/tokenizer.h"
#include "text/utf8.h"

namespace terdoc {
namespace {

using Clock = std::chrono::steady_clock;

double MillisecondsSince(Clock::time_point start) {
  return std::chrono::duration<double, std::milli>(Clock::now() - start)
      .count();
}

std::string Fixed(double value, int digits) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%.*f", digits, value);
  return buffer;
}

// 화면 폭(한글 2칸)을 기준으로 오른쪽을 공백으로 채움
std::string PadRight(const std::string& text, int width) {
  const int used = DisplayWidth(text);
  return used >= width ? text + " " : text + std::string(width - used, ' ');
}

// 화면 폭 max_width를 넘으면 자르고 "…"을 붙임. 줄바꿈은 " | "로 바꿈
std::string Clip(const std::string& text, int max_width) {
  std::string out;
  int used = 0;
  for (CodePoint ch : DecodeUtf8(text)) {
    if (ch == '\n') {
      out += " | ";
      used += 3;
      continue;
    }
    const int width = DisplayWidth(ch);
    if (used + width > max_width) return out + "…";
    AppendUtf8(ch, out);
    used += width;
  }
  return out;
}

std::string Join(const std::vector<std::string>& items) {
  std::string out;
  for (const std::string& item : items) out += (out.empty() ? "" : ", ") + item;
  return out;
}

std::unique_ptr<Ranker> MakeRanker(const std::string& name) {
  if (name == "bm25") return std::make_unique<Bm25Ranker>();
  if (name == "tfidf") return std::make_unique<TfIdfCosineRanker>();
  if (name == "tf") return std::make_unique<TfCosineRanker>();
  return nullptr;
}

bool LoadFolder(const std::string& folder, SearchIndex& index, int& files,
                std::ostream& err) {
  files = index.AddFolder(folder);
  if (files < 0) {
    err << "폴더를 열 수 없음: " << folder << "\n";
    return false;
  }
  if (index.size() == 0) {
    err << "폴더에 .tdoc·.txt 보고서가 없음: " << folder << "\n";
    return false;
  }
  return true;
}

struct EvalQuery {
  std::string text;
  std::vector<std::string> relevant;
};

bool LoadQueries(const std::string& path, std::vector<EvalQuery>& queries,
                 std::ostream& err) {
  std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
  if (!in) {
    err << "질의 파일을 열 수 없음: " << path << "\n";
    return false;
  }
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    const std::size_t tab = line.find('\t');
    if (tab == std::string::npos) continue;
    EvalQuery query{line.substr(0, tab), {}};
    std::string answers = line.substr(tab + 1) + ",";
    for (std::size_t start = 0, comma; (comma = answers.find(',', start)) !=
                                       std::string::npos;
         start = comma + 1) {
      if (comma > start) {
        query.relevant.push_back(answers.substr(start, comma - start));
      }
    }
    queries.push_back(query);
  }
  if (queries.empty()) {
    err << "질의가 없음: " << path << "\n";
    return false;
  }
  return true;
}

// 검색 결과를 파일 이름 순위로 바꿈
std::vector<std::string> RankedFiles(const SearchIndex& index,
                                     const std::vector<SearchHit>& hits) {
  std::vector<std::string> files;
  for (const SearchHit& hit : hits) {
    files.push_back(index.passage(hit.id).source);
  }
  return files;
}

void PrintClassification(const std::string& name,
                         const ClassificationReport& report,
                         std::ostream& out) {
  out << PadRight(name, 16) << Fixed(report.accuracy, 3) << "     "
      << Fixed(report.macro_f1, 3) << "\n";
}

void PrintConfusion(const std::vector<std::string>& labels,
                    const ClassificationReport& report, std::ostream& out) {
  out << PadRight("정답 \\ 예측", 12);
  for (const std::string& label : labels) out << PadRight(label, 9);
  out << "F1\n";
  for (std::size_t row = 0; row < labels.size(); ++row) {
    out << PadRight(labels[row], 12);
    for (int count : report.confusion[row]) {
      out << PadRight(std::to_string(count), 9);
    }
    out << Fixed(report.f1[row], 3) << "\n";
  }
}

std::vector<int> PredictAll(TextClassifier& classifier,
                            const std::vector<Example>& examples) {
  std::vector<int> predicted;
  for (const Example& example : examples) {
    predicted.push_back(classifier.Predict(example.text));
  }
  return predicted;
}

}  // namespace

int RunSearchCommand(const std::vector<std::string>& args, std::ostream& out,
                     std::ostream& err) {
  if (args.size() < 2 || args.size() > 3) {
    err << "사용법: terdoc --search <폴더> <질의> [bm25|tfidf|tf]\n";
    return 1;
  }
  const std::string method = args.size() == 3 ? args[2] : "bm25";
  const std::unique_ptr<Ranker> ranker = MakeRanker(method);
  if (!ranker) {
    err << "점수 방법은 bm25, tfidf, tf 중 하나임: " << method << "\n";
    return 1;
  }
  SearchIndex index;
  int files = 0;
  if (!LoadFolder(args[0], index, files, err)) return 1;

  const std::string& query = args[1];
  const bool choseong = IsChoseongQuery(query);
  const Clock::time_point start = Clock::now();
  const std::vector<SearchHit> hits =
      choseong ? SearchChoseong(index, query, 3)
               : Search(index, *ranker, query, 3);
  const double elapsed = MillisecondsSince(start);

  out << "\"" << query << "\" 검색 (" << (choseong ? "초성" : ranker->Name())
      << ", 파일 " << files << "개, 문단 " << index.size() << "개, "
      << Fixed(elapsed, 2) << "ms)\n";
  if (hits.empty()) {
    out << "비슷한 기록이 없음\n";
    return 0;
  }
  for (std::size_t rank = 0; rank < hits.size(); ++rank) {
    const Passage& passage = index.passage(hits[rank].id);
    out << rank + 1 << ". " << passage.source << " " << passage.paragraph
        << "번 문단 (점수 " << Fixed(hits[rank].score, 3) << ")\n"
        << "   " << Clip(passage.text, 110) << "\n";
  }
  return 0;
}

int RunSearchEvalCommand(const std::vector<std::string>& args,
                         std::ostream& out, std::ostream& err) {
  if (args.size() != 2) {
    err << "사용법: terdoc --search-eval <폴더> <질의 파일>\n";
    return 1;
  }
  // 토큰 나누기 2가지(수업의 공백 단어, 음절 2-gram) × 점수 3가지를 비교함
  SearchIndex word_index(Tokenization::kWords);
  SearchIndex bigram_index(Tokenization::kBigrams);
  int files = 0;
  if (!LoadFolder(args[0], word_index, files, err) ||
      !LoadFolder(args[0], bigram_index, files, err)) {
    return 1;
  }
  std::vector<EvalQuery> queries;
  if (!LoadQueries(args[1], queries, err)) return 1;

  std::vector<std::unique_ptr<Ranker>> rankers;
  rankers.push_back(std::make_unique<TfCosineRanker>());
  rankers.push_back(std::make_unique<TfIdfCosineRanker>());
  rankers.push_back(std::make_unique<Bm25Ranker>());
  struct Method {
    const SearchIndex* index;
    const Ranker* ranker;
    std::string name;
    double p1 = 0.0;
    double recall3 = 0.0;
    double mrr = 0.0;
  };
  std::vector<Method> methods;
  for (const SearchIndex* index : {&word_index, &bigram_index}) {
    const std::string tokens =
        index == &word_index ? "공백 단어" : "음절 2-gram";
    for (const auto& ranker : rankers) {
      methods.push_back({index, ranker.get(), tokens + " + " + ranker->Name()});
    }
  }

  out << "질의 " << queries.size() << "개, 파일 " << files << "개, 문단 "
      << bigram_index.size() << "개\n";
  out << "표의 숫자는 첫 정답 파일의 순위 (-는 순위에 없음)\n\n";
  out << PadRight("", 46) << PadRight("공백 단어(수업)", 24) << "음절 2-gram\n";
  out << PadRight("번호", 6) << PadRight("질의", 40);
  for (int group = 0; group < 2; ++group) {
    out << PadRight("TF", 6) << PadRight("TF-IDF", 8) << PadRight("BM25", 10);
  }
  out << "\n";

  for (std::size_t q = 0; q < queries.size(); ++q) {
    out << PadRight(std::to_string(q + 1), 6)
        << PadRight(Clip(queries[q].text, 38), 40);
    for (std::size_t m = 0; m < methods.size(); ++m) {
      Method& method = methods[m];
      const std::vector<std::string> ranked =
          RankedFiles(*method.index, Search(*method.index, *method.ranker,
                                            queries[q].text,
                                            method.index->size()));
      const double reciprocal = ReciprocalRank(ranked, queries[q].relevant);
      method.p1 += PrecisionAtK(ranked, queries[q].relevant, 1);
      method.recall3 += RecallAtK(ranked, queries[q].relevant, 3);
      method.mrr += reciprocal;
      const int width = m % 3 == 0 ? 6 : (m % 3 == 1 ? 8 : 10);
      out << PadRight(reciprocal > 0.0
                          ? std::to_string(static_cast<int>(
                                1.0 / reciprocal + 0.5))
                          : "-",
                      width);
    }
    out << "\n";
  }
  const double n = static_cast<double>(queries.size());
  out << "\n" << PadRight("방법", 30) << PadRight("P@1", 10)
      << PadRight("Recall@3", 10) << "MRR\n";
  for (const Method& method : methods) {
    out << PadRight(method.name, 30) << PadRight(Fixed(method.p1 / n, 3), 10)
        << PadRight(Fixed(method.recall3 / n, 3), 10)
        << Fixed(method.mrr / n, 3) << "\n";
  }
  return 0;
}

int RunTrainCommand(const std::vector<std::string>& args, std::ostream& out,
                    std::ostream& err) {
  if (args.size() != 3) {
    err << "사용법: terdoc --train <학습 파일> <평가 파일> <모델 파일>\n";
    return 1;
  }
  std::vector<std::string> labels;
  std::vector<Example> train;
  std::vector<Example> test;
  std::string error;
  if (!LoadExamples(args[0], labels, train, error) ||
      !LoadExamples(args[1], labels, test, error)) {
    err << error << "\n";
    return 1;
  }
  if (train.empty() || labels.size() < 2) {
    err << "학습 데이터에 유형이 2개 이상 있어야 함\n";
    return 1;
  }
  const int classes = static_cast<int>(labels.size());
  out << "학습 데이터 " << train.size() << "문장, 평가 데이터 " << test.size()
      << "문장, 유형 " << classes << "개 (" << Join(labels) << ")\n";

  MlpClassifier mlp;
  const MlpOptions& options = mlp.options();
  out << "DNN: 입력 " << options.buckets << " → Dense " << options.hidden
      << " → ReLU → Dense " << classes << " → Softmax, Adam(학습률 "
      << options.learning_rate << "), 미니배치 " << options.batch_size
      << ", 에폭 " << options.epochs << ", 시드 " << options.seed << "\n";
  Clock::time_point start = Clock::now();
  mlp.Train(train, classes);
  const double train_ms = MillisecondsSince(start);
  const std::vector<double>& losses = mlp.loss_history();
  for (std::size_t epoch = 0; epoch < losses.size(); ++epoch) {
    if (epoch == 0 || (epoch + 1) % 5 == 0) {
      out << "  에폭 " << PadRight(std::to_string(epoch + 1), 3) << " 손실 "
          << Fixed(losses[epoch], 4) << "\n";
    }
  }
  out << "학습 시간 " << Fixed(train_ms, 1) << "ms\n\n";

  NaiveBayesClassifier bayes;
  bayes.Train(train, classes);

  std::vector<int> truth;
  for (const Example& example : test) truth.push_back(example.label);
  start = Clock::now();
  const std::vector<int> mlp_predicted = PredictAll(mlp, test);
  const double classify_ms =
      test.empty() ? 0.0 : MillisecondsSince(start) / test.size();
  const ClassificationReport mlp_report =
      EvaluateClassification(truth, mlp_predicted, classes);
  const ClassificationReport bayes_report =
      EvaluateClassification(truth, PredictAll(bayes, test), classes);

  out << "평가 데이터 결과\n" << PadRight("모델", 16) << "정확도    macro-F1\n";
  PrintClassification(mlp.Name(), mlp_report, out);
  PrintClassification(bayes.Name(), bayes_report, out);
  out << "\nDNN 혼동 행렬 (행: 정답, 열: 예측)\n";
  PrintConfusion(labels, mlp_report, out);

  out << "\nDNN이 틀린 문장\n";
  int wrong = 0;
  for (std::size_t i = 0; i < test.size(); ++i) {
    if (mlp_predicted[i] == truth[i]) continue;
    ++wrong;
    out << "  [정답 " << labels[truth[i]] << " → 예측 "
        << labels[mlp_predicted[i]] << "] " << test[i].text << "\n";
  }
  if (wrong == 0) out << "  없음\n";
  out << "문장 하나 분류 시간 평균 " << Fixed(classify_ms, 3) << "ms\n";

  if (!mlp.Save(args[2], labels, error)) {
    err << error << "\n";
    return 1;
  }
  std::error_code ignored;
  const auto bytes =
      std::filesystem::file_size(std::filesystem::u8path(args[2]), ignored);
  out << "모델 저장: " << args[2] << " (" << bytes << "바이트)\n";
  return 0;
}

int RunClassifyCommand(const std::vector<std::string>& args,
                       std::ostream& out, std::ostream& err) {
  if (args.size() != 2) {
    err << "사용법: terdoc --classify <모델 파일> <문장>\n";
    return 1;
  }
  MlpClassifier mlp;
  std::vector<std::string> labels;
  std::string error;
  if (!mlp.Load(args[0], labels, error)) {
    err << error << "\n";
    return 1;
  }
  const Clock::time_point start = Clock::now();
  const Vector probabilities = mlp.Probabilities(args[1]);
  const double elapsed = MillisecondsSince(start);
  if (probabilities.size() != labels.size()) {
    err << "모델의 유형 수가 맞지 않음\n";
    return 1;
  }
  std::vector<std::size_t> order(labels.size());
  for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
  std::stable_sort(order.begin(), order.end(),
                   [&](std::size_t a, std::size_t b) {
                     return probabilities[a] > probabilities[b];
                   });
  out << "\"" << args[1] << "\"\n";
  for (std::size_t index : order) {
    const int bar = static_cast<int>(probabilities[index] * 30 + 0.5);
    std::string bars;
    for (int i = 0; i < bar; ++i) bars += "█";
    out << "  " << PadRight(labels[index], 10)
        << Fixed(probabilities[index], 3) << "  " << bars << "\n";
  }
  out << "→ " << labels[order[0]] << " (분류 시간 " << Fixed(elapsed, 3)
      << "ms)\n";
  return 0;
}

}  // namespace terdoc
