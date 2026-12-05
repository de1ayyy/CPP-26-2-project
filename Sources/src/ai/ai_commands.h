// 명령줄에서 AI 도우미 기능(비슷한 장애 찾기, 장애 유형 분류)을 실행함.
// main.cpp가 옵션 뒤의 인자를 넘겨 부르고, 결과는 out에, 오류는 err에 씀.
// 출력 스트림을 인자로 받아 테스트에서도 결과를 확인할 수 있음.

#ifndef TERDOC_AI_AI_COMMANDS_H_
#define TERDOC_AI_AI_COMMANDS_H_

#include <iosfwd>
#include <string>
#include <vector>

namespace terdoc {

// terdoc --search <폴더> <질의> [bm25|tfidf|tf]
// 폴더의 보고서에서 질의와 비슷한 문단을 파일마다 하나씩, 3개까지 보여 줌.
// 질의가 초성(ㄷㅅㅋ)이면 초성 검색을 함.
int RunSearchCommand(const std::vector<std::string>& args, std::ostream& out,
                     std::ostream& err);

// terdoc --search-eval <폴더> <질의 파일>
// 질의마다 정답 파일의 순위를 TF·TF-IDF·BM25로 비교하고 P@1, Recall@3, MRR을 냄.
int RunSearchEvalCommand(const std::vector<std::string>& args,
                         std::ostream& out, std::ostream& err);

// terdoc --train <학습 파일> <평가 파일> <모델 파일>
// DNN을 학습해 저장하고, 평가 데이터로 나이브 베이즈와 정확도를 비교함.
int RunTrainCommand(const std::vector<std::string>& args, std::ostream& out,
                    std::ostream& err);

// terdoc --classify <모델 파일> <문장>
// 문장의 장애 유형별 확률을 보여 줌.
int RunClassifyCommand(const std::vector<std::string>& args,
                       std::ostream& out, std::ostream& err);

}  // namespace terdoc

#endif  // TERDOC_AI_AI_COMMANDS_H_
