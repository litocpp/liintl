export module liintl:table;
import rstd;

namespace liintl
{
template<class T, rstd::size_t N>
constexpr auto table_at(T (&values [[clang::lifetimebound]])[N], rstd::size_t index) -> T& {
    if (index >= N) rstd::panic("invalid table index");
    [[unsafe]] { return values[index]; }
}

// Each block starts with a zero offset and includes one trailing end offset.
template<unsigned Count, unsigned BlockSize>
struct TextPool {
    static constexpr unsigned block_count = (Count + BlockSize - 1) / BlockSize;
    rstd::ref<rstd::str>      blocks[block_count];
    unsigned short            offsets[Count + block_count];

    auto get(unsigned index) const -> rstd::ref<rstd::str> {
        const auto block = index / BlockSize;
        const auto start = index + block;
        return table_at(blocks, block)
            .get(rstd::usize(table_at(offsets, start)), rstd::usize(table_at(offsets, start + 1)))
            .unwrap();
    }
};
} // namespace liintl
