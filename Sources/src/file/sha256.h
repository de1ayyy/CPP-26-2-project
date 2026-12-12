// SHA-256 해시(FIPS 180-4). 버전 저장(34번)과 해시 체인(36번)에서 문서
// 내용이 바뀌었는지 확인하는 데 씀. 외부 라이브러리 없이 직접 구현함.
// 큰 파일은 Update를 여러 번 불러 나눠 넣을 수 있음.

#ifndef TERDOC_FILE_SHA256_H_
#define TERDOC_FILE_SHA256_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace terdoc {

using Sha256Digest = std::array<std::uint8_t, 32>;

class Sha256 {
 public:
  Sha256();

  // data를 이어서 넣음
  void Update(const void* data, std::size_t size);
  void Update(const std::string& data) { Update(data.data(), data.size()); }

  // 남은 블록을 채워 해시를 끝냄. 끝낸 뒤에는 처음 상태로 돌아감
  Sha256Digest Finish();

 private:
  // 64바이트 블록 하나를 처리함
  void Compress(const std::uint8_t* block);

  std::array<std::uint32_t, 8> state_;
  std::array<std::uint8_t, 64> buffer_;
  std::size_t buffered_ = 0;   // buffer_에 모인 바이트 수
  std::uint64_t total_ = 0;    // 지금까지 넣은 바이트 수
};

// data 전체의 해시
Sha256Digest Sha256Of(const std::string& data);

// 해시를 소문자 16진수 64글자로 바꿈
std::string ToHex(const Sha256Digest& digest);

}  // namespace terdoc

#endif  // TERDOC_FILE_SHA256_H_
