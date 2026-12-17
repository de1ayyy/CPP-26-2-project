#include "ai/log_parser.h"

#include <unordered_map>

namespace terdoc {

std::vector<std::string> SplitLogTokens(const std::string& line) {
  std::vector<std::string> tokens;
  std::string token;
  for (char ch : line) {
    if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
      if (!token.empty()) tokens.push_back(token);
      token.clear();
    } else {
      token += ch;
    }
  }
  if (!token.empty()) tokens.push_back(token);
  return tokens;
}

std::string MaskLogToken(const std::string& token) {
  for (char ch : token) {
    if (ch >= '0' && ch <= '9') return kWildcard;
  }
  return token;
}

std::string JoinLogTokens(const std::vector<std::string>& tokens) {
  std::string text;
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    if (i > 0) text += ' ';
    text += tokens[i];
  }
  return text;
}

LogParser::LogParser(double similarity, int depth, std::size_t max_children)
    : similarity_(similarity),
      depth_(depth < 3 ? 3 : depth),
      max_children_(max_children == 0 ? 1 : max_children) {}

LogParser::Node* LogParser::Child(Node* node, const std::string& key) {
  auto found = node->children.find(key);
  if (found != node->children.end()) return found->second.get();
  // 새 토큰이 너무 많으면(바뀌는 값일 가능성이 큼) <*> 자식으로 모음
  const bool room = node->children.size() < max_children_;
  const std::string& use = (key == kWildcard || room) ? key : kWildcard;
  std::unique_ptr<Node>& child = node->children[use];
  if (!child) child = std::make_unique<Node>();
  return child.get();
}

double LogParser::Similarity(const std::vector<std::string>& pattern,
                             const std::vector<std::string>& tokens) {
  // 줄에서 이미 <*>로 가린 자리(숫자가 든 값)는 세지 않고, 나머지 자리 중
  // 템플릿과 같은 토큰의 비율을 냄. 템플릿의 <*> 자리는 같다고 보지 않음
  std::size_t same = 0;
  std::size_t known = 0;
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    if (tokens[i] == kWildcard) continue;
    ++known;
    if (pattern[i] == tokens[i]) ++same;
  }
  if (known == 0) return 1.0;  // 모든 자리가 값이면 모양이 같은 것으로 봄
  return static_cast<double>(same) / static_cast<double>(known);
}

std::size_t LogParser::Add(const std::string& line) {
  std::vector<std::string> tokens = SplitLogTokens(line);
  if (tokens.empty()) return npos;
  for (std::string& token : tokens) token = MaskLogToken(token);

  // 1층: 토큰 수, 그다음 앞 토큰 (depth - 2)개
  Node* node = Child(&root_, std::to_string(tokens.size()));
  const std::size_t layers = static_cast<std::size_t>(depth_ - 2);
  for (std::size_t i = 0; i < layers && i < tokens.size(); ++i) {
    node = Child(node, tokens[i]);
  }

  // 잎의 묶음 중 가장 비슷한 묶음
  std::size_t best = npos;
  double best_similarity = -1.0;
  for (std::size_t group : node->groups) {
    const double similarity = Similarity(groups_[group].tokens, tokens);
    if (similarity > best_similarity) {
      best_similarity = similarity;
      best = group;
    }
  }
  if (best != npos && best_similarity >= similarity_) {
    LogGroup& group = groups_[best];
    for (std::size_t i = 0; i < tokens.size(); ++i) {
      if (group.tokens[i] != tokens[i]) group.tokens[i] = kWildcard;
    }
    ++group.count;
    return best;
  }
  LogGroup group;
  group.tokens = tokens;
  group.count = 1;
  groups_.push_back(group);
  node->groups.push_back(groups_.size() - 1);
  return groups_.size() - 1;
}

std::string LogParser::Template(std::size_t group) const {
  return JoinLogTokens(groups_[group].tokens);
}

std::vector<std::size_t> GroupByMaskedText(
    const std::vector<std::string>& lines) {
  std::unordered_map<std::string, std::size_t> ids;
  std::vector<std::size_t> groups;
  groups.reserve(lines.size());
  for (const std::string& line : lines) {
    std::vector<std::string> tokens = SplitLogTokens(line);
    for (std::string& token : tokens) token = MaskLogToken(token);
    const std::string key = JoinLogTokens(tokens);
    auto inserted = ids.emplace(key, ids.size());
    groups.push_back(inserted.first->second);
  }
  return groups;
}

double GroupingAccuracy(const std::vector<std::string>& truth,
                        const std::vector<std::size_t>& predicted) {
  if (truth.empty() || truth.size() != predicted.size()) return 0.0;
  std::unordered_map<std::string, std::size_t> truth_sizes;
  for (const std::string& label : truth) ++truth_sizes[label];
  std::unordered_map<std::size_t, std::vector<std::size_t>> members;
  for (std::size_t i = 0; i < predicted.size(); ++i) {
    members[predicted[i]].push_back(i);
  }

  std::size_t correct = 0;
  for (const auto& entry : members) {
    const std::vector<std::size_t>& lines = entry.second;
    const std::string& label = truth[lines.front()];
    bool same = truth_sizes[label] == lines.size();
    for (std::size_t i = 1; same && i < lines.size(); ++i) {
      same = truth[lines[i]] == label;
    }
    if (same) correct += lines.size();
  }
  return static_cast<double>(correct) / static_cast<double>(truth.size());
}

std::vector<std::vector<std::string>> ParseCsv(const std::string& text) {
  std::vector<std::vector<std::string>> rows;
  std::vector<std::string> row;
  std::string field;
  bool quoted = false;
  bool row_started = false;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char ch = text[i];
    if (quoted) {
      if (ch == '"' && i + 1 < text.size() && text[i + 1] == '"') {
        field += '"';
        ++i;
      } else if (ch == '"') {
        quoted = false;
      } else {
        field += ch;
      }
      continue;
    }
    row_started = true;
    if (ch == '"') {
      quoted = true;
    } else if (ch == ',') {
      row.push_back(field);
      field.clear();
    } else if (ch == '\n' || ch == '\r') {
      if (ch == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
      row.push_back(field);
      rows.push_back(row);
      row.clear();
      field.clear();
      row_started = false;
    } else {
      field += ch;
    }
  }
  if (row_started || !field.empty() || !row.empty()) {
    row.push_back(field);
    rows.push_back(row);
  }
  return rows;
}

}  // namespace terdoc
