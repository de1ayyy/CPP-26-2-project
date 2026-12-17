#include "ai/neural_net.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <istream>
#include <ostream>
#include <utility>

#include "ai/random.h"

namespace terdoc {
namespace {

void WriteInt(std::ostream& out, std::int32_t value) {
  out.write(reinterpret_cast<const char*>(&value), sizeof(value));
}

bool ReadInt(std::istream& in, std::int32_t& value) {
  return static_cast<bool>(
      in.read(reinterpret_cast<char*>(&value), sizeof(value)));
}

void WriteValues(std::ostream& out, const Vector& values) {
  out.write(reinterpret_cast<const char*>(values.data()),
            static_cast<std::streamsize>(values.size() * sizeof(double)));
}

bool ReadValues(std::istream& in, Vector& values) {
  return static_cast<bool>(
      in.read(reinterpret_cast<char*>(values.data()),
              static_cast<std::streamsize>(values.size() * sizeof(double))));
}

void WriteString(std::ostream& out, const std::string& text) {
  WriteInt(out, static_cast<std::int32_t>(text.size()));
  out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

bool ReadString(std::istream& in, std::string& text) {
  std::int32_t size = 0;
  if (!ReadInt(in, size) || size < 0 || size > 64) return false;
  text.assign(static_cast<std::size_t>(size), '\0');
  return static_cast<bool>(in.read(&text[0], size));
}

// Adam 한 번: 기울기 평균과 제곱 평균을 갱신하고, 처음 몇 번의 치우침을
// 보정한 값으로 가중치를 고침
void AdamUpdate(const AdamOptions& options, int step, double scale,
                double decay, Vector& values, Vector& grads, Vector& m,
                Vector& v) {
  const double correction1 = 1.0 - std::pow(options.beta1, step);
  const double correction2 = 1.0 - std::pow(options.beta2, step);
  for (std::size_t i = 0; i < values.size(); ++i) {
    const double g = grads[i] * scale;
    m[i] = options.beta1 * m[i] + (1.0 - options.beta1) * g;
    v[i] = options.beta2 * v[i] + (1.0 - options.beta2) * g * g;
    const double m_hat = m[i] / correction1;
    const double v_hat = v[i] / correction2;
    const double before = values[i];
    values[i] -= options.learning_rate * m_hat /
                 (std::sqrt(v_hat) + options.epsilon);
    // 감쇠는 고치기 전 값에 비례해 따로 뺌 (0이면 전과 같은 계산)
    if (decay != 0.0) values[i] -= options.learning_rate * decay * before;
    grads[i] = 0.0;
  }
}

}  // namespace

Dense::Dense(int inputs, int outputs)
    : inputs_(inputs),
      outputs_(outputs),
      weights_(static_cast<std::size_t>(inputs) * outputs, 0.0),
      bias_(outputs, 0.0),
      weight_grad_(weights_.size(), 0.0),
      bias_grad_(outputs, 0.0),
      weight_m_(weights_.size(), 0.0),
      weight_v_(weights_.size(), 0.0),
      bias_m_(outputs, 0.0),
      bias_v_(outputs, 0.0) {}

Dense::Dense(int inputs, int outputs, std::mt19937& random)
    : Dense(inputs, outputs) {
  const double deviation = std::sqrt(2.0 / inputs);
  for (double& w : weights_) w = deviation * StandardNormal(random);
}

Vector Dense::Forward(const Vector& input) {
  input_ = input;
  // 입력은 대부분 0(문장에 없는 토큰)이므로 0이 아닌 칸만 곱함
  std::vector<int> nonzero;
  for (int i = 0; i < inputs_; ++i) {
    if (input[i] != 0.0) nonzero.push_back(i);
  }
  Vector output(bias_);
  for (int o = 0; o < outputs_; ++o) {
    const double* row = &weights_[Index(o, 0)];
    double sum = 0.0;
    for (int i : nonzero) sum += row[i] * input[i];
    output[o] += sum;
  }
  return output;
}

Vector Dense::Backward(const Vector& output_grad) {
  Vector input_grad(inputs_, 0.0);
  for (int o = 0; o < outputs_; ++o) {
    const double g = output_grad[o];
    if (g == 0.0) continue;
    bias_grad_[o] += g;
    const std::size_t row = Index(o, 0);
    for (int i = 0; i < inputs_; ++i) {
      weight_grad_[row + i] += g * input_[i];  // dL/dw = dL/dy × x
      input_grad[i] += g * weights_[row + i];  // dL/dx = Σ dL/dy × w
    }
  }
  return input_grad;
}

void Dense::Update(const AdamOptions& options, int step, double scale) {
  AdamUpdate(options, step, scale, options.weight_decay, weights_,
             weight_grad_, weight_m_, weight_v_);
  AdamUpdate(options, step, scale, 0.0, bias_, bias_grad_, bias_m_, bias_v_);
}

void Dense::Save(std::ostream& out) const {
  WriteInt(out, inputs_);
  WriteInt(out, outputs_);
  WriteValues(out, weights_);
  WriteValues(out, bias_);
}

bool Dense::Load(std::istream& in) {
  return ReadValues(in, weights_) && ReadValues(in, bias_);
}

Vector ReLU::Forward(const Vector& input) {
  input_ = input;
  Vector output(input);
  for (double& x : output) x = std::max(0.0, x);
  return output;
}

Vector ReLU::Backward(const Vector& output_grad) {
  Vector input_grad(output_grad);
  for (std::size_t i = 0; i < input_grad.size(); ++i) {
    if (input_[i] <= 0.0) input_grad[i] = 0.0;  // 꺼진 뉴런은 기울기도 0
  }
  return input_grad;
}

Vector Softmax(const Vector& logits) {
  if (logits.empty()) return {};
  const double largest = *std::max_element(logits.begin(), logits.end());
  Vector probabilities(logits.size());
  double sum = 0.0;
  for (std::size_t i = 0; i < logits.size(); ++i) {
    probabilities[i] = std::exp(logits[i] - largest);
    sum += probabilities[i];
  }
  for (double& p : probabilities) p /= sum;
  return probabilities;
}

void NeuralNet::Add(std::unique_ptr<Layer> layer) {
  layers_.push_back(std::move(layer));
}

Vector NeuralNet::Forward(const Vector& input) {
  Vector x = input;
  for (const std::unique_ptr<Layer>& layer : layers_) {
    x = layer->Forward(x);  // 가상 함수: 층 종류에 맞는 Forward가 실행됨
  }
  return x;
}

Vector NeuralNet::Predict(const Vector& input) {
  return Softmax(Forward(input));
}

double NeuralNet::Loss(const Vector& input, int label) {
  const Vector probabilities = Predict(input);
  return -std::log(std::max(probabilities[label], 1e-12));
}

double NeuralNet::Accumulate(const Vector& input, int label) {
  Vector grad = Predict(input);
  const double loss = -std::log(std::max(grad[label], 1e-12));
  grad[label] -= 1.0;  // 확률 - 원-핫
  for (auto it = layers_.rbegin(); it != layers_.rend(); ++it) {
    grad = (*it)->Backward(grad);
  }
  return loss;
}

void NeuralNet::Step(const AdamOptions& options, int batch_size) {
  ++step_;
  const double scale = batch_size > 0 ? 1.0 / batch_size : 1.0;
  for (const std::unique_ptr<Layer>& layer : layers_) {
    layer->Update(options, step_, scale);
  }
}

void NeuralNet::Save(std::ostream& out) const {
  WriteInt(out, static_cast<std::int32_t>(layers_.size()));
  for (const std::unique_ptr<Layer>& layer : layers_) {
    WriteString(out, layer->Name());
    layer->Save(out);
  }
}

bool NeuralNet::Load(std::istream& in) {
  std::int32_t count = 0;
  if (!ReadInt(in, count) || count < 0 || count > 64) return false;
  std::vector<std::unique_ptr<Layer>> layers;
  for (std::int32_t i = 0; i < count; ++i) {
    std::string name;
    if (!ReadString(in, name)) return false;
    std::unique_ptr<Layer> layer;
    if (name == "Dense") {
      std::int32_t inputs = 0;
      std::int32_t outputs = 0;
      if (!ReadInt(in, inputs) || !ReadInt(in, outputs) || inputs <= 0 ||
          outputs <= 0 || inputs > (1 << 20) || outputs > (1 << 20)) {
        return false;
      }
      layer = std::make_unique<Dense>(inputs, outputs);
    } else if (name == "ReLU") {
      layer = std::make_unique<ReLU>();
    } else {
      return false;  // 모르는 층
    }
    if (!layer->Load(in)) return false;
    layers.push_back(std::move(layer));
  }
  layers_ = std::move(layers);
  step_ = 0;
  return true;
}

}  // namespace terdoc
