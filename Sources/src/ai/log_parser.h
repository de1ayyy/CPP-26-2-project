// 로그 줄을 템플릿으로 묶는 로그 파서 (Drain 방식).
//
// 로그 한 줄은 고정된 글과 바뀌는 값(시각, 번호, 경로)으로 이루어짐.
//   "PacketResponder 1 for block blk_3887 terminating"
//   "PacketResponder 0 for block blk_6952 terminating"
// 바뀌는 값을 <*>로 바꾼 "PacketResponder <*> for block <*> terminating"을
// 템플릿이라 하고, 같은 템플릿의 줄을 한 묶음으로 셈.
//
// Drain(He 외, ICWS 2017)은 줄을 하나씩 받으며 바로 묶음(미리 학습하지 않음).
//   1층: 토큰 수, 2~3층: 앞 토큰 2개로 고정 깊이 트리를 내려가고,
//   잎에 있는 묶음 중 같은 자리 토큰의 비율이 기준(0.5) 이상인 묶음에 넣으며
//   (숫자가 들어 미리 <*>로 가린 자리는 비율에서 뺌)
//   다른 자리는 <*>로 바꿈. 맞는 묶음이 없으면 새 묶음을 만듦.
// 트리 깊이가 고정되어 줄마다 비교할 묶음이 잎 하나의 묶음뿐임.

#ifndef TERDOC_AI_LOG_PARSER_H_
#define TERDOC_AI_LOG_PARSER_H_

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace terdoc {

// 바뀌는 값을 나타내는 토큰
constexpr char kWildcard[] = "<*>";

// 공백(빈칸, 탭)으로 토큰을 나눔
std::vector<std::string> SplitLogTokens(const std::string& line);

// 숫자가 든 토큰(번호, 시각, IP 주소, 16진수, blk_3887 등)은 <*>로 바꿈
std::string MaskLogToken(const std::string& token);

// 토큰을 빈칸으로 이어 붙임
std::string JoinLogTokens(const std::vector<std::string>& tokens);

// 묶음 하나
struct LogGroup {
  std::vector<std::string> tokens;  // 템플릿 토큰
  std::size_t count = 0;            // 묶인 줄 수
};

class LogParser {
 public:
  // similarity: 묶음에 넣는 기준 (같은 자리 토큰의 비율)
  // depth: 트리 깊이 (뿌리, 토큰 수 층, 잎을 포함. 4면 앞 토큰 2개를 씀)
  // max_children: 한 노드의 자식 수 한도. 넘으면 <*> 자식으로 보냄
  explicit LogParser(double similarity = 0.5, int depth = 4,
                     std::size_t max_children = 100);

  // 줄을 묶고 그 묶음의 번호를 돌려줌. 토큰이 없는 줄은 묶지 않고 npos
  std::size_t Add(const std::string& line);

  const std::vector<LogGroup>& groups() const { return groups_; }

  // 묶음의 템플릿 글
  std::string Template(std::size_t group) const;

  static constexpr std::size_t npos = static_cast<std::size_t>(-1);

 private:
  struct Node {
    std::map<std::string, std::unique_ptr<Node>> children;
    std::vector<std::size_t> groups;  // 잎이면 이 잎에 있는 묶음 번호
  };

  // key 자식을 찾고, 없으면 만듦
  Node* Child(Node* node, const std::string& key);
  // 줄에서 <*>가 아닌 자리 중 템플릿과 같은 토큰의 비율
  static double Similarity(const std::vector<std::string>& pattern,
                           const std::vector<std::string>& tokens);

  double similarity_;
  int depth_;
  std::size_t max_children_;
  Node root_;
  std::vector<LogGroup> groups_;
};

// 비교 기준: 숫자가 든 토큰만 <*>로 가린 뒤 글이 같은 줄끼리 묶음.
// 줄마다 묶음 번호를 돌려줌 (토큰이 없는 줄도 빈 글 묶음 하나로 셈)
std::vector<std::size_t> GroupByMaskedText(
    const std::vector<std::string>& lines);

// 묶음 정확도(grouping accuracy, Zhu 외 ICSE-SEIP 2019): 줄의 묶음에 든
// 줄들이 정답 묶음의 줄들과 정확히 같으면 그 줄은 맞게 묶인 것으로 보고,
// 맞게 묶인 줄의 비율을 냄. truth와 predicted는 줄마다 정답 이름과 묶음 번호
double GroupingAccuracy(const std::vector<std::string>& truth,
                        const std::vector<std::size_t>& predicted);

// 쉼표로 나눈 표(CSV)를 읽음. 큰따옴표로 감싼 칸 안의 쉼표, 줄바꿈과
// ""(따옴표 하나)를 처리함
std::vector<std::vector<std::string>> ParseCsv(const std::string& text);

}  // namespace terdoc

#endif  // TERDOC_AI_LOG_PARSER_H_
