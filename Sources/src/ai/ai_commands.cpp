#include "ai/ai_commands.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <ostream>
#include <set>
#include <system_error>

#include "ai/action_draft.h"
#include "ai/log_parser.h"
#include "ai/log_summary.h"
#include "ai/metrics.h"
#include "ai/report_assistant.h"
#include "ai/search_index.h"
#include "ai/text_classifier.h"
#include "ai/tokenizer.h"
#include "ai/type_guesser.h"
#include "edit/report_template.h"
#include "file/document_file.h"
#include "file/version_store.h"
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
    err << "사용법: terdoc --search <폴더> <질의> [tfidf|bm25|tf]\n";
    return 1;
  }
  // 12/17 다시 평가(교차 검증)에서 고른 TF-IDF 코사인 + 문단 합을 기본으로 씀
  const std::string method = args.size() == 3 ? args[2] : "tfidf";
  const std::unique_ptr<Ranker> ranker = MakeRanker(method);
  if (!ranker) {
    err << "점수 방법은 tfidf, bm25, tf 중 하나임: " << method << "\n";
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

namespace {

// 질의 하나를 한 방법으로 찾았을 때의 점수
struct QueryScore {
  double p1 = 0.0;
  double recall3 = 0.0;
  double reciprocal = 0.0;
};

QueryScore ScoreQuery(const SearchIndex& index, const Ranker& ranker,
                      FileScore file_score, const EvalQuery& query) {
  const std::vector<std::string> ranked = RankedFiles(
      index, Search(index, ranker, query.text, index.size(), file_score));
  return {PrecisionAtK(ranked, query.relevant, 1),
          RecallAtK(ranked, query.relevant, 3),
          ReciprocalRank(ranked, query.relevant)};
}

std::string RankText(double reciprocal) {
  return reciprocal > 0.0
             ? std::to_string(static_cast<int>(1.0 / reciprocal + 0.5))
             : "-";
}

const char* FileScoreName(FileScore file_score) {
  return file_score == FileScore::kPassageSum ? "문단 합" : "최고 문단";
}

// 질의를 번호 % 5로 다섯 묶음으로 나누고, 한 묶음을 뺀 질의로 방법을 고른 뒤 뺀
// 묶음으로 잼. 평가 질의로 방법을 고르면 결과가 실제보다 좋게 나오므로, 고를 때
// 쓰지 않은 질의의 점수만 모아 "가장 좋은 방법을 고르는 절차"의 성능을 어림함.
struct CvCandidate {
  std::string name;
  const std::vector<QueryScore>* scores;  // 질의마다
};

void PrintCrossValidation(const std::vector<CvCandidate>& candidates,
                          std::size_t query_count, std::ostream& out) {
  constexpr std::size_t kFolds = 5;
  out << "\n5겹 교차 검증 (질의 번호를 5로 나눈 나머지로 묶음, 후보는 위 "
      << candidates.size() << "가지 방법)\n";
  out << PadRight("묶음", 6) << PadRight("질의", 6)
      << PadRight("나머지 질의로 고른 방법", 46) << PadRight("P@1", 8)
      << "MRR\n";
  double held_p1 = 0.0;
  double held_mrr = 0.0;
  for (std::size_t fold = 0; fold < kFolds; ++fold) {
    std::size_t best = 0;
    double best_p1 = -1.0;
    double best_mrr = -1.0;
    for (std::size_t c = 0; c < candidates.size(); ++c) {
      double p1 = 0.0;
      double mrr = 0.0;
      for (std::size_t q = 0; q < query_count; ++q) {
        if (q % kFolds == fold) continue;
        p1 += (*candidates[c].scores)[q].p1;
        mrr += (*candidates[c].scores)[q].reciprocal;
      }
      // P@1이 같으면 MRR로, 그것도 같으면 앞의 후보를 고름
      if (p1 > best_p1 + 1e-9 ||
          (p1 > best_p1 - 1e-9 && mrr > best_mrr + 1e-9)) {
        best = c;
        best_p1 = p1;
        best_mrr = mrr;
      }
    }
    double p1 = 0.0;
    double mrr = 0.0;
    int count = 0;
    for (std::size_t q = fold; q < query_count; q += kFolds) {
      p1 += (*candidates[best].scores)[q].p1;
      mrr += (*candidates[best].scores)[q].reciprocal;
      ++count;
    }
    held_p1 += p1;
    held_mrr += mrr;
    out << PadRight(std::to_string(fold + 1), 6)
        << PadRight(std::to_string(count), 6)
        << PadRight(candidates[best].name, 46)
        << PadRight(Fixed(count ? p1 / count : 0.0, 3), 8)
        << Fixed(count ? mrr / count : 0.0, 3) << "\n";
  }
  const double n = static_cast<double>(query_count);
  out << "교차 검증 P@1 " << Fixed(held_p1 / n, 3) << ", MRR "
      << Fixed(held_mrr / n, 3) << " (고를 때 쓰지 않은 질의만 모음)\n";
}

}  // namespace

int RunSearchEvalCommand(const std::vector<std::string>& args,
                         std::ostream& out, std::ostream& err) {
  if (args.size() != 2) {
    err << "사용법: terdoc --search-eval <폴더> <질의 파일>\n";
    return 1;
  }
  // 토큰 나누기 2가지(수업의 공백 단어, 음절 2-gram) × 점수 3가지 × 파일 점수
  // 2가지(가장 높은 문단, 문단 합)를 비교함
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
    FileScore file_score;
    std::string name;
    std::vector<QueryScore> scores;
  };
  std::vector<Method> methods;  // 문단 합 6개 다음에 가장 높은 문단 6개
  for (FileScore file_score :
       {FileScore::kPassageSum, FileScore::kBestPassage}) {
    for (const SearchIndex* index : {&word_index, &bigram_index}) {
      const std::string tokens =
          index == &word_index ? "공백 단어" : "음절 2-gram";
      for (const auto& ranker : rankers) {
        Method method{index, ranker.get(), file_score,
                      tokens + " + " + ranker->Name(), {}};
        for (const EvalQuery& query : queries) {
          method.scores.push_back(
              ScoreQuery(*index, *ranker, file_score, query));
        }
        methods.push_back(method);
      }
    }
  }

  out << "질의 " << queries.size() << "개, 파일 " << files << "개, 문단 "
      << bigram_index.size() << "개\n";
  out << "표의 숫자는 첫 정답 파일의 순위 (-는 순위에 없음). 파일 점수는 문단 "
         "점수의 합이고, 끝 칸은 가장 높은 문단으로 정한 2-gram BM25(12/17 "
         "전)임\n\n";
  out << PadRight("", 46) << PadRight("공백 단어(수업)", 24)
      << PadRight("음절 2-gram", 24) << "최고 문단\n";
  out << PadRight("번호", 6) << PadRight("질의", 40);
  for (int group = 0; group < 2; ++group) {
    out << PadRight("TF", 6) << PadRight("TF-IDF", 8) << PadRight("BM25", 10);
  }
  out << "BM25\n";
  for (std::size_t q = 0; q < queries.size(); ++q) {
    out << PadRight(std::to_string(q + 1), 6)
        << PadRight(Clip(queries[q].text, 38), 40);
    for (std::size_t m = 0; m < 6; ++m) {
      const int width = m % 3 == 0 ? 6 : (m % 3 == 1 ? 8 : 10);
      out << PadRight(RankText(methods[m].scores[q].reciprocal), width);
    }
    out << RankText(methods[11].scores[q].reciprocal) << "\n";
  }
  const double n = static_cast<double>(queries.size());
  out << "\n" << PadRight("방법", 30) << PadRight("파일 점수", 12)
      << PadRight("P@1", 10) << PadRight("Recall@3", 10) << "MRR\n";
  for (const Method& method : methods) {
    double p1 = 0.0;
    double recall3 = 0.0;
    double mrr = 0.0;
    for (const QueryScore& score : method.scores) {
      p1 += score.p1;
      recall3 += score.recall3;
      mrr += score.reciprocal;
    }
    out << PadRight(method.name, 30)
        << PadRight(FileScoreName(method.file_score), 12)
        << PadRight(Fixed(p1 / n, 3), 10) << PadRight(Fixed(recall3 / n, 3), 10)
        << Fixed(mrr / n, 3) << "\n";
  }
  std::vector<CvCandidate> candidates;
  for (const Method& method : methods) {
    candidates.push_back(
        {method.name + ", " + FileScoreName(method.file_score),
         &method.scores});
  }
  PrintCrossValidation(candidates, queries.size(), out);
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

namespace {

// 유형마다 나온 순서대로 0, 1, …, folds-1을 돌려 가며 붙임.
// 어느 묶음이든 유형 비율이 전체와 거의 같음(층화 나누기).
std::vector<int> StratifiedFolds(const std::vector<Example>& examples,
                                 int classes, int folds) {
  std::vector<int> seen(static_cast<std::size_t>(classes), 0);
  std::vector<int> fold;
  for (const Example& example : examples) {
    fold.push_back(seen[example.label]++ % folds);
  }
  return fold;
}

ClassificationReport Evaluate(TextClassifier& classifier,
                              const std::vector<Example>& train,
                              const std::vector<Example>& test, int classes) {
  classifier.Train(train, classes);
  std::vector<int> truth;
  for (const Example& example : test) truth.push_back(example.label);
  return EvaluateClassification(truth, PredictAll(classifier, test), classes);
}

double MlpAccuracy(const std::vector<Example>& train,
                   const std::vector<Example>& test, int classes,
                   const MlpOptions& options) {
  MlpClassifier mlp(options);
  return Evaluate(mlp, train, test, classes).accuracy;
}

std::string MeanAndDeviation(const std::vector<double>& values) {
  double mean = 0.0;
  for (double value : values) mean += value;
  mean /= values.empty() ? 1.0 : static_cast<double>(values.size());
  double square = 0.0;
  for (double value : values) square += (value - mean) * (value - mean);
  const double deviation =
      values.size() > 1 ? std::sqrt(square / (values.size() - 1)) : 0.0;
  return Fixed(mean, 3) + " ± " + Fixed(deviation, 3);
}

}  // namespace

int RunTrainEvalCommand(const std::vector<std::string>& args,
                        std::ostream& out, std::ostream& err) {
  if (args.size() != 2) {
    err << "사용법: terdoc --train-eval <학습 파일> <평가 파일>\n";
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
  if (train.empty() || test.empty() || labels.size() < 2) {
    err << "학습·평가 데이터가 있고 유형이 2개 이상 있어야 함\n";
    return 1;
  }
  const int classes = static_cast<int>(labels.size());
  out << "학습 데이터 " << train.size() << "문장, 평가 데이터 " << test.size()
      << "문장, 유형 " << classes << "개\n";

  // 1) 학습 데이터의 1/5을 검증용으로 떼어 에폭 수와 가중치 감쇠를 고름.
  //    평가 데이터는 고를 때 쓰지 않음
  const std::vector<int> split = StratifiedFolds(train, classes, 5);
  std::vector<Example> fit;
  std::vector<Example> valid;
  for (std::size_t i = 0; i < train.size(); ++i) {
    (split[i] == 4 ? valid : fit).push_back(train[i]);
  }
  const std::vector<int> epoch_choices = {10, 20, 30, 40, 50, 60, 80};
  const std::vector<double> decay_choices = {0.0, 0.01, 0.1, 1.0};
  out << "\n1) 검증용 분리: 학습 " << fit.size() << "문장으로 학습, 검증 "
      << valid.size() << "문장의 정확도 (행: 가중치 감쇠, 열: 에폭)\n";
  out << PadRight("감쇠", 8);
  for (int epochs : epoch_choices) out << PadRight(std::to_string(epochs), 8);
  out << "\n";
  // 기본값(에폭 40, 감쇠 0)보다 검증 정확도가 높은 설정이 있을 때만 바꿈.
  // 검증 문장이 적어 한두 문장 차이는 흔하므로, 같으면 기본값을 둠
  MlpOptions chosen;
  double best = MlpAccuracy(fit, valid, classes, chosen);
  for (double decay : decay_choices) {
    out << PadRight(Fixed(decay, 2), 8);
    for (int epochs : epoch_choices) {
      MlpOptions options;
      options.epochs = epochs;
      options.weight_decay = decay;
      const double accuracy = MlpAccuracy(fit, valid, classes, options);
      out << PadRight(Fixed(accuracy, 3), 8);
      // 기본값보다 높은 것 가운데 감쇠가 작고 에폭이 적은(먼저 본) 설정
      if (accuracy > best + 1e-9) {
        best = accuracy;
        chosen = options;
      }
    }
    out << "\n";
  }
  out << "고른 설정 (기본값보다 높을 때만 바꿈): 에폭 " << chosen.epochs << ", 감쇠 "
      << Fixed(chosen.weight_decay, 2) << " (검증 정확도 " << Fixed(best, 3)
      << ")\n";

  // 2) 고른 설정으로 학습 데이터 전체를 다시 학습해 평가 데이터로 한 번 잼
  out << "\n2) 평가 데이터 (학습에 쓰지 않은 " << test.size() << "문장)\n";
  const MlpOptions defaults;
  MlpClassifier default_mlp(defaults);
  MlpClassifier chosen_mlp(chosen);
  NaiveBayesClassifier bayes;
  out << "DNN 기본값: 에폭 " << defaults.epochs << ", 감쇠 "
      << Fixed(defaults.weight_decay, 2) << " / 고른 설정: 에폭 "
      << chosen.epochs << ", 감쇠 " << Fixed(chosen.weight_decay, 2) << "\n";
  out << PadRight("모델", 30) << "정확도    macro-F1\n";
  PrintClassification(PadRight("DNN 기본값", 30),
                      Evaluate(default_mlp, train, test, classes), out);
  PrintClassification(PadRight("DNN 고른 설정", 30),
                      Evaluate(chosen_mlp, train, test, classes), out);
  PrintClassification(PadRight(bayes.Name(), 30),
                      Evaluate(bayes, train, test, classes), out);

  // 3) 학습과 평가 데이터를 합쳐 5겹 교차 검증 (평가 60문장 한 번보다 덜 흔들림)
  std::vector<Example> all = train;
  all.insert(all.end(), test.begin(), test.end());
  const std::vector<int> folds = StratifiedFolds(all, classes, 5);
  out << "\n3) 5겹 교차 검증 (" << all.size()
      << "문장을 유형 비율대로 다섯 묶음으로 나눔)\n"
      << PadRight("묶음", 6) << PadRight("DNN 기본", 12)
      << PadRight("DNN 고른 설정", 16) << "나이브 베이즈\n";
  std::vector<double> default_scores;
  std::vector<double> chosen_scores;
  std::vector<double> bayes_scores;
  for (int fold = 0; fold < 5; ++fold) {
    std::vector<Example> fold_train;
    std::vector<Example> fold_test;
    for (std::size_t i = 0; i < all.size(); ++i) {
      (folds[i] == fold ? fold_test : fold_train).push_back(all[i]);
    }
    default_scores.push_back(
        MlpAccuracy(fold_train, fold_test, classes, defaults));
    chosen_scores.push_back(
        MlpAccuracy(fold_train, fold_test, classes, chosen));
    NaiveBayesClassifier fold_bayes;
    bayes_scores.push_back(
        Evaluate(fold_bayes, fold_train, fold_test, classes).accuracy);
    out << PadRight(std::to_string(fold + 1), 6)
        << PadRight(Fixed(default_scores.back(), 3), 12)
        << PadRight(Fixed(chosen_scores.back(), 3), 16)
        << Fixed(bayes_scores.back(), 3) << "\n";
  }
  out << PadRight("평균", 6) << PadRight(MeanAndDeviation(default_scores), 12)
      << " " << PadRight(MeanAndDeviation(chosen_scores), 15) << " "
      << MeanAndDeviation(bayes_scores) << "\n";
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

int RunLogSummaryCommand(const std::vector<std::string>& args,
                         std::ostream& out, std::ostream& err) {
  if (args.empty() || args.size() > 2) {
    err << "사용법: terdoc --logs <로그 파일> [시작-끝]\n";
    return 1;
  }
  std::string input = "#" + args[0];
  if (args.size() == 2) input += " " + args[1];
  std::string record;
  std::string error;
  if (!MakeSummaryRecord(input, CurrentReportTime(), record, error)) {
    err << error << "\n";
    return 1;
  }
  out << record;
  return 0;
}

int RunLogEvalCommand(const std::vector<std::string>& args, std::ostream& out,
                      std::ostream& err) {
  double similarity = 0.5;
  std::vector<std::string> files;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--st" && i + 1 < args.size()) {
      similarity = std::atof(args[++i].c_str());
    } else {
      files.push_back(args[i]);
    }
  }
  if (files.empty() || similarity <= 0.0 || similarity > 1.0) {
    err << "사용법: terdoc --log-eval <정답 표.csv>... [--st 기준]\n"
        << "  표는 Loghub의 *_log_structured.csv (Content, EventId 칸)\n";
    return 1;
  }
  out << "로그 묶음 정확도 (Drain 기준 " << Fixed(similarity, 2) << ")\n";
  out << PadRight("데이터", 14) << PadRight("줄", 7)
      << PadRight("정답 묶음", 11) << PadRight("단순 묶기", 11)
      << PadRight("Drain", 8) << PadRight("Drain 묶음", 12) << "시간(ms)\n";
  double baseline_sum = 0.0;
  double drain_sum = 0.0;
  std::vector<std::string> all_lines;
  for (const std::string& path : files) {
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    if (!in) {
      err << "표를 열 수 없음: " << path << "\n";
      return 1;
    }
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    const std::vector<std::vector<std::string>> rows = ParseCsv(text);
    std::size_t content = 0;
    std::size_t event = 0;
    bool found_content = false;
    bool found_event = false;
    for (std::size_t i = 0; !rows.empty() && i < rows[0].size(); ++i) {
      if (rows[0][i] == "Content") content = i, found_content = true;
      if (rows[0][i] == "EventId") event = i, found_event = true;
    }
    if (!found_content || !found_event) {
      err << "Content, EventId 칸이 없음: " << path << "\n";
      return 1;
    }
    std::vector<std::string> lines;
    std::vector<std::string> truth;
    for (std::size_t r = 1; r < rows.size(); ++r) {
      if (rows[r].size() <= std::max(content, event)) continue;
      lines.push_back(rows[r][content]);
      truth.push_back(rows[r][event]);
    }
    if (lines.empty()) {
      err << "줄이 없음: " << path << "\n";
      return 1;
    }
    const Clock::time_point start = Clock::now();
    LogParser parser(similarity);
    std::vector<std::size_t> groups;
    for (const std::string& line : lines) {
      const std::size_t group = parser.Add(line);
      groups.push_back(group == LogParser::npos ? parser.groups().size()
                                                : group);
    }
    const double elapsed = MillisecondsSince(start);
    const double baseline = GroupingAccuracy(truth, GroupByMaskedText(lines));
    const double drain = GroupingAccuracy(truth, groups);
    baseline_sum += baseline;
    drain_sum += drain;
    const std::set<std::string> labels(truth.begin(), truth.end());
    std::string name = std::filesystem::u8path(path).filename().u8string();
    name = name.substr(0, name.find('_'));
    out << PadRight(name, 14) << PadRight(std::to_string(lines.size()), 7)
        << PadRight(std::to_string(labels.size()), 11)
        << PadRight(Fixed(baseline, 3), 11) << PadRight(Fixed(drain, 3), 8)
        << PadRight(std::to_string(parser.groups().size()), 12)
        << Fixed(elapsed, 1) << "\n";
    all_lines.insert(all_lines.end(), lines.begin(), lines.end());
  }
  const double count = static_cast<double>(files.size());
  out << PadRight("평균", 32) << PadRight(Fixed(baseline_sum / count, 3), 11)
      << Fixed(drain_sum / count, 3) << "\n";

  // 모든 표의 줄을 이어 한 번에 요약하는 시간 (이상 찾기까지 포함)
  const Clock::time_point start = Clock::now();
  const LogSummary summary = SummarizeLog(all_lines);
  const double elapsed = MillisecondsSince(start);
  out << "전체 " << all_lines.size() << "줄 요약: " << Fixed(elapsed, 1)
      << "ms, 묶음 " << summary.groups << "개\n";
  return 0;
}

namespace {

// 문서 파일(.tdoc이 아니면 글 파일)을 UTF-8 글로 읽음
bool ReadDocumentText(const std::string& path, std::string& text,
                      std::ostream& err) {
  std::u32string body;
  switch (LoadDocument(path, body)) {
    case LoadResult::kOk:
      text.clear();
      for (char32_t ch : body) AppendUtf8(ch, text);
      return true;
    case LoadResult::kNotDocument: {
      std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
      text.assign(std::istreambuf_iterator<char>(in),
                  std::istreambuf_iterator<char>());
      if (in || in.eof()) return true;
      break;
    }
    case LoadResult::kNotFound:
    case LoadResult::kReadError:
      break;
  }
  err << "문서를 읽을 수 없음: " << path << "\n";
  return false;
}

// 고른 문장끼리의 평균 비슷한 정도 (문장이 2개보다 적으면 0)
double MeanPairSimilarity(const std::vector<DraftSentence>& sentences) {
  double sum = 0.0;
  int pairs = 0;
  for (std::size_t i = 0; i < sentences.size(); ++i) {
    for (std::size_t j = 0; j < i; ++j) {
      sum += TokenCosine(Tokenize(sentences[i].text),
                         Tokenize(sentences[j].text));
      ++pairs;
    }
  }
  return pairs == 0 ? 0.0 : sum / pairs;
}

// 시험용 사본 폴더. 임시 폴더 아래 정한 이름으로 만들고 끝나면 지움
class DraftEvalCopy {
 public:
  DraftEvalCopy()
      : path_(std::filesystem::temp_directory_path() /
              "terdoc_draft_eval") {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
    std::filesystem::create_directories(path_, ignored);
  }
  ~DraftEvalCopy() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  std::string File(const std::string& name) const {
    return (path_ / std::filesystem::u8path(name)).u8string();
  }
  std::string folder() const { return path_.u8string(); }

 private:
  std::filesystem::path path_;
};

}  // namespace

int RunDraftCommand(const std::vector<std::string>& args, std::ostream& out,
                    std::ostream& err) {
  if (args.size() < 2 || args.size() > 3) {
    err << "사용법: terdoc --draft <폴더> <문서> [모델 파일]\n";
    return 1;
  }
  std::string document;
  if (!ReadDocumentText(args[1], document, err)) return 1;
  std::string type;
  if (args.size() == 3) {
    TypeGuesser guesser;
    std::string error;
    if (!guesser.Load(args[2], error)) {
      err << error << "\n";
      return 1;
    }
    type = ReportTypeValue(guesser.Guess(document));
  }
  const std::string query = DraftQuery(document, document, type);
  if (query.find_first_not_of(" \t\r\n") == std::string::npos) {
    err << "질의로 쓸 증상이 없음: " << args[1] << "\n";
    return 1;
  }
  ReportAssistant assistant(
      args[0], std::filesystem::u8path(args[1]).filename().u8string());
  std::string error;
  const ActionDraft draft = assistant.DraftActions(query, document, true,
                                                   error);
  if (!error.empty()) {
    err << error << "\n";
    return 1;
  }
  out << "조치 초안 (질의: " << Clip(draft.query, 60) << ")\n";
  if (draft.sentences.empty()) out << "고를 조치 문장이 없음\n";
  for (std::size_t i = 0; i < draft.sentences.size(); ++i) {
    out << i + 1 << ". " << DraftLine(draft.sentences[i]) << "  관련 "
        << Fixed(draft.sentences[i].relevance, 2) << "\n";
  }
  if (draft.dropped > 0) {
    out << "(저장 뒤 바뀌었거나 체인이 끊긴 근거 " << draft.dropped
        << "개는 뺐음)\n";
  }
  return 0;
}

int RunDraftEvalCommand(const std::vector<std::string>& args,
                        std::ostream& out, std::ostream& err) {
  if (args.size() != 2) {
    err << "사용법: terdoc --draft-eval <폴더> <질의 파일>\n";
    return 1;
  }
  std::vector<EvalQuery> queries;
  if (!LoadQueries(args[1], queries, err)) return 1;

  // 1. 점수 순과 MMR 비교
  ReportAssistant assistant(args[0], "");
  out << "조치 초안 고르기 (질의 " << queries.size() << "개, 문장 "
      << kDraftSentences << "개씩)\n";
  out << PadRight("방법", 18) << PadRight("Hit@3", 8)
      << PadRight("정답 문장 비율", 16) << PadRight("문장끼리 비슷한 정도", 22)
      << "근거 보고서 수\n";
  // λ = 1은 점수 순과 같으므로 점수 순 줄로 씀
  for (const double lambda : {1.0, 0.5, kMmrLambda, 0.9}) {
    const bool mmr = lambda < 1.0;
    int hits = 0;
    int relevant = 0;
    int picked = 0;
    double redundancy = 0.0;
    double reports = 0.0;
    for (const EvalQuery& query : queries) {
      std::string error;
      const ActionDraft draft =
          assistant.DraftActions(query.text, "", mmr, error, lambda);
      if (!error.empty()) {
        err << error << "\n";
        return 1;
      }
      std::set<std::string> sources;
      bool hit = false;
      for (const DraftSentence& sentence : draft.sentences) {
        sources.insert(sentence.source);
        const bool from_answer =
            std::find(query.relevant.begin(), query.relevant.end(),
                      sentence.source) != query.relevant.end();
        hit = hit || from_answer;
        relevant += from_answer ? 1 : 0;
        ++picked;
      }
      hits += hit ? 1 : 0;
      redundancy += MeanPairSimilarity(draft.sentences);
      reports += static_cast<double>(sources.size());
    }
    const double n = static_cast<double>(queries.size());
    const std::string name =
        !mmr ? "점수 순"
             : "MMR (λ=" + Fixed(lambda, 1) +
                   (lambda == kMmrLambda ? ", 사용)" : ")");
    out << PadRight(name, 18)
        << PadRight(Fixed(hits / n, 3), 8)
        << PadRight(Fixed(picked == 0 ? 0.0
                                      : static_cast<double>(relevant) / picked,
                          3),
                    16)
        << PadRight(Fixed(redundancy / n, 3), 22)
        << Fixed(reports / n, 2) << "\n";
  }

  // 2. 근거 검증: 사본에 버전을 남긴 뒤 일부를 고침
  namespace fs = std::filesystem;
  std::vector<std::string> names;
  std::error_code code;
  for (const fs::directory_entry& entry :
       fs::directory_iterator(fs::u8path(args[0]), code)) {
    if (entry.path().extension() == ".tdoc") {
      names.push_back(entry.path().filename().u8string());
    }
  }
  std::sort(names.begin(), names.end());
  if (names.size() < 9) {
    err << "근거 검증에는 보고서가 9개 이상 필요함\n";
    return 1;
  }
  const DraftEvalCopy copy;
  for (const std::string& name : names) {
    std::u32string text;
    VersionInfo saved;
    std::string error;
    if (LoadDocument((fs::u8path(args[0]) / fs::u8path(name)).u8string(),
                     text) != LoadResult::kOk ||
        !SaveDocument(copy.File(name), text, error) ||
        VersionStore(copy.File(name))
                .Save(text, "2026-12-18 09:00", saved, error) !=
            VersionResult::kOk) {
      err << "사본을 만들 수 없음: " << name << " " << error << "\n";
      return 1;
    }
  }
  // 0·4·8번째는 저장 뒤 조치 칸을 고치고, 2번째는 버전 목록 줄을 고치고,
  // 6번째는 버전을 지움
  std::set<std::string> tampered;
  for (std::size_t i : {0, 4, 8}) {
    std::u32string text;
    std::string error;
    LoadDocument(copy.File(names[i]), text);
    for (char32_t ch : DecodeUtf8(" 서버를 바로 재부팅함.")) text += ch;
    SaveDocument(copy.File(names[i]), text, error);
    tampered.insert(names[i]);
  }
  {
    const std::string index = VersionStore(copy.File(names[2])).IndexPath();
    std::ifstream in(fs::u8path(index), std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)),
                      std::istreambuf_iterator<char>());
    in.close();
    const std::size_t at = bytes.find("09:00");
    if (at != std::string::npos) bytes.replace(at, 5, "09:01");
    std::ofstream(fs::u8path(index), std::ios::binary) << bytes;
    tampered.insert(names[2]);
  }
  fs::remove_all(fs::u8path(VersionStore(copy.File(names[6])).folder()), code);

  ReportAssistant copied(copy.folder(), "");
  int total = 0;
  int cited = 0;
  int verified = 0;
  int no_versions = 0;
  int wrong = 0;
  std::size_t dropped = 0;
  for (const EvalQuery& query : queries) {
    std::string error;
    const ActionDraft draft = copied.DraftActions(query.text, "", true, error);
    dropped += draft.dropped;
    for (const DraftSentence& sentence : draft.sentences) {
      ++total;
      if (!sentence.source.empty() && sentence.paragraph > 0) ++cited;
      if (sentence.evidence.state == EvidenceState::kVerified) ++verified;
      if (sentence.evidence.state == EvidenceState::kNoVersions) ++no_versions;
      if (tampered.count(sentence.source) > 0) ++wrong;
    }
  }
  out << "\n근거 검증 (보고서 " << names.size()
      << "개 사본에 버전을 남긴 뒤 3개는 본문을, 1개는 버전 목록을 고치고 "
         "1개는 버전을 지움)\n";
  out << "낸 문장 " << total << "개 | 출처 있음 " << cited << "개 | 검증됨 "
      << verified << "개 | 버전 없음 " << no_versions
      << "개 | 고친 근거에서 낸 문장 " << wrong << "개 | 뺀 근거 " << dropped
      << "번\n";
  return 0;
}

}  // namespace terdoc
