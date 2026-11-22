// 문서를 터독터독 형식(.tdoc)으로 저장하고 엶.
// 파일의 첫 줄은 형식 이름과 버전("TERDOC 1")이고, 그 뒤에 본문을 UTF-8로 저장함.

#ifndef TERDOC_FILE_DOCUMENT_FILE_H_
#define TERDOC_FILE_DOCUMENT_FILE_H_

#include <string>

namespace terdoc {

enum class LoadResult {
  kOk,
  kNotFound,     // 파일이 없음 (새 문서로 시작함)
  kNotDocument,  // 터독터독 문서가 아님
  kReadError,    // 파일을 읽을 수 없음
};

// 파일을 읽어 본문을 text에 넣음.
LoadResult LoadDocument(const std::string& path, std::u32string& text);

// 본문을 path에 저장함. 임시 파일에 먼저 쓴 뒤 이름을 바꾸므로, 저장 중에
// 끊겨도 기존 파일은 그대로 남음. 실패하면 error에 이유를 적고 false를 반환함.
bool SaveDocument(const std::string& path, const std::u32string& text,
                  std::string& error);

}  // namespace terdoc

#endif  // TERDOC_FILE_DOCUMENT_FILE_H_
