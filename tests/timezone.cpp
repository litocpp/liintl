#include <rstd/test/gtest.hpp>
import liintl;
import rstd;
import rstd.test;
using namespace rstd::prelude;
using namespace rstd::literals;
using namespace liintl;

TEST(TimeZone, Identifiers) {
    auto link = TimeZoneId::parse("aSiA/calCuTTa"_str).unwrap();
    EXPECT_EQ(link.name(), "Asia/Calcutta"_str);
    EXPECT_EQ(link.primary_name(), "Asia/Kolkata"_str);
    EXPECT_EQ(link.region(), "IN"_str);
    EXPECT_EQ(TimeZoneId::parse("Pacific/Truk"_str).unwrap().primary_name(), "Pacific/Chuuk"_str);
    EXPECT_EQ(TimeZoneId::parse("GMT"_str).unwrap().primary_name(), "UTC"_str);
    EXPECT_TRUE(TimeZoneId::parse("Etc/Unknown"_str).is_none());
    for (auto name : primary_time_zones())
        EXPECT_EQ(TimeZoneId::parse(name).unwrap().primary_name(), name);
}

TEST(TimeZone, TransitionBoundaries) {
    auto zone = TimeZoneId::parse("America/New_York"_str).unwrap();
    EXPECT_EQ(zone.next_transition(-5364662400LL).unwrap(), -2717650800LL);
    EXPECT_EQ(zone.offset_at(1572760799), -14400);
    EXPECT_EQ(zone.offset_at(1572760800), -18000);
    EXPECT_EQ(zone.previous_transition(1572760801).unwrap(), 1572760800);
    EXPECT_EQ(zone.previous_transition(1572760800).unwrap(), 1552201200);
    EXPECT_EQ(zone.next_transition(1572760799).unwrap(), 1572760800);
    EXPECT_EQ(zone.next_transition(1572760800).unwrap(), 1583650800);
    auto cycle = 146097LL * 86400;
    EXPECT_EQ(zone.next_transition(1572760800 + cycle).unwrap(), 1583650800 + cycle);
    EXPECT_EQ(zone.offset_at(1572760800 + cycle), -18000);
    EXPECT_TRUE(TimeZoneId {}.next_transition(0).is_none());
}

TEST(TimeZone, LocalCandidates) {
    auto zone    = TimeZoneId::parse("America/New_York"_str).unwrap();
    auto overlap = zone.local_offsets(1572760800 - 16200);
    EXPECT_EQ(overlap.kind, LocalOffsets::Kind::Overlap);
    EXPECT_EQ(overlap.before, -14400);
    EXPECT_EQ(overlap.after, -18000);
    auto gap = zone.local_offsets(1583650800 - 16200);
    EXPECT_EQ(gap.kind, LocalOffsets::Kind::Gap);
    EXPECT_EQ(gap.transition, 1583650800);
    EXPECT_EQ(zone.local_offsets(1583650800 - 14400).kind, LocalOffsets::Kind::Unique);
}
