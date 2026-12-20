#pragma once
#include <cstddef>
#include <cstdint>

namespace PatchRelocation {

inline bool IsShortJcc(std::uint8_t opcode) {
    return opcode>=0x70 && opcode<=0x7F;
}

inline std::uint8_t InvertShortJcc(std::uint8_t opcode) {
    return IsShortJcc(opcode) ? static_cast<std::uint8_t>(opcode^0x01) : 0;
}

inline std::uintptr_t Rel8Target(
    std::uintptr_t instructionAddress,
    std::int8_t displacement)
{
    return instructionAddress+2+static_cast<std::intptr_t>(displacement);
}

inline std::size_t Rel8JccTrampolineSize(
    std::size_t stolen,
    std::size_t branchOffset)
{
    if (branchOffset+2>stolen)
        return 0;
    const std::size_t suffixBytes=stolen-(branchOffset+2);
    return branchOffset+2+14+suffixBytes+14;
}

}
