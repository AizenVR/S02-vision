#include "curves.hpp"
#include <cmath>
#include <limits>

namespace xuwyx::recovered {
namespace {
bool unit_interval(float value) noexcept { return value >= 0.0f && value <= 1.0f; }
float fallback_endpoint(float value) noexcept { return value < 0.5f ? 0.0f : 1.0f; }
}

float inverse_bezier_time(float value,float control1,float control2) noexcept {
    const float linear = control1 * 3.0f;
    const float cubic = (linear - control2 * 3.0f) + 1.0f;
    const float quadratic = control2 * 3.0f + control1 * -6.0f;
    if (std::abs(cubic) > 0.001f) {
        const float triple = cubic * 3.0f;
        const float shift = -quadratic / triple;
        const float p = linear / triple - shift * shift;
        const float q = shift * shift * shift
            + (linear * quadratic + value * triple) / (cubic * (cubic * 6.0f));
        const float discriminant = q * q + p * p * p;
        float root;
        if (discriminant >= 0.0f) {
            root = shift + std::cbrt(q + std::sqrt(discriminant))
                + std::cbrt(q - std::sqrt(discriminant));
        } else {
            float radius = std::cbrt(std::sqrt(q * q - discriminant));
            radius += radius;
            const float phase = std::atan2(std::sqrt(-discriminant),q) / 3.0f;
            root = shift + std::cos(phase) * radius;
            if (unit_interval(root)) return root;
            root = shift + std::cos(phase + 2.0943952f) * radius;
            if (unit_interval(root)) return root;
            root = shift + std::cos(phase - 2.0943952f) * radius;
        }
        return unit_interval(root) ? root : fallback_endpoint(value);
    }
    if (std::abs(quadratic) <= 0.001f)
        return std::abs(linear) > 0.001f ? value / linear : 0.0f;
    const float discriminant = std::sqrt(linear * linear + value * (quadratic * 4.0f));
    float root = (-linear - discriminant) / (quadratic + quadratic);
    if (unit_interval(root)) return root;
    root = (discriminant - linear) / (quadratic + quadratic);
    return unit_interval(root) ? root : fallback_endpoint(value);
}

float evaluate_curve_segment(float time,const CurveKey& left,const CurveKey& right) noexcept {
    const float delta = right.time - left.time;
    float result = left.value;
    if (delta > 0.0f && (left.weighted_mode & 2) == 0 && (right.weighted_mode & 1) == 0) {
        const float duration = delta >= 0.0001f ? delta : 0.0001f;
        const float elapsed = time - left.time;
        const float value_delta = right.value - left.value;
        const float quadratic = (value_delta * 3.0f
            - duration * (left.out_tangent + left.out_tangent + right.in_tangent))
            / (duration * duration);
        const float cubic = (duration * (left.out_tangent + right.in_tangent)
            - (value_delta + value_delta)) / (duration * duration * duration);
        result = left.value + elapsed * (left.out_tangent + elapsed * (quadratic + elapsed * cubic));
    } else if (delta > 0.0f) {
        const float left_weight = (left.weighted_mode & 2) != 0 ? left.out_weight : 0.33333334f;
        const float right_weight = (right.weighted_mode & 1) != 0 ? right.in_weight : 0.33333334f;
        const float parameter = inverse_bezier_time((time-left.time)/delta,left_weight,1.0f-right_weight);
        const float complement = 1.0f - parameter;
        result = parameter * parameter * parameter * right.value
            + left.value * complement * complement * complement
            + (left.value + delta * left_weight * left.out_tangent)
                * parameter * complement * complement * 3.0f
            + parameter * parameter * complement * 3.0f
                * (right.value - delta * right_weight * right.in_tangent);
    }
    const float infinity = std::numeric_limits<float>::infinity();
    if (left.out_tangent == infinity || right.in_tangent == infinity) return left.value;
    if (left.out_tangent == -infinity || right.in_tangent == -infinity) return right.value;
    return result;
}

bool evaluate_curve(float time,const Curve& curve,float& output) noexcept {
    // The original assumes a nonempty vector; keep an explicit public-API guard.
    if (!curve.keys || curve.count == 0) return false;
    const auto& first = curve.keys[0];
    const auto& last = curve.keys[curve.count-1];
    if (curve.count == 1) { output = first.value; return true; }
    if (last.time <= first.time) return false;
    float wrapped = time;
    const bool before = time < first.time;
    if (before || time >= last.time) {
        const auto mode = before ? curve.before : curve.after;
        const float range = last.time-first.time;
        if (mode == CurveWrap::Clamp) wrapped = before ? first.time : last.time;
        else {
            const float period = mode == CurveWrap::PingPong ? range+range : range;
            const float remainder = (time-first.time)
                - period * std::floor((time-first.time)/period);
            wrapped = first.time + (mode == CurveWrap::PingPong && remainder > range
                ? period-remainder : remainder);
        }
    }
    if (!(wrapped > first.time)) { output = first.value; return true; }
    if (!(wrapped < last.time)) { output = last.value; return true; }
    std::size_t low = 0, high = curve.count;
    while (low < high) {
        const auto middle = low + (high-low)/2;
        if (curve.keys[middle].time <= wrapped) low = middle+1;
        else high = middle;
    }
    if (low == 0 || low == curve.count) return false;
    output = evaluate_curve_segment(wrapped,curve.keys[low-1],curve.keys[low]);
    return std::isfinite(output);
}
}
