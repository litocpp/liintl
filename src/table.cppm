export module liintl:table;
import rstd;

namespace liintl
{
template<class T, rstd::size_t N>
constexpr auto table_at(T (&values [[clang::lifetimebound]])[N], rstd::size_t index) -> T& {
    if (index >= N) rstd::panic("invalid table index");
    [[unsafe]] { return values[index]; }
}
} // namespace liintl
