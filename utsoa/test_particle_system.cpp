#include "particle_system.hpp"
#include "particle_record.hpp"
#include "point.hpp"
#include "vector.hpp"
#include <gtest/gtest.h>
#include <cstddef>
#include <vector>
#include <ranges> // std::views::zip

namespace{

    // A particle with velocity 0.
    soa::particle_values make_values(double mass, double radius, double x, double y) {
        soa::particle_values p;
        p.mass = mass;
        p.radius = radius;
        p.x = x;
        p.y = y;
        return p;
    }

}


// add_particle and particle_count

TEST(test_particle_system, new_system_is_empty) {
    soa::particle_system const system;
    EXPECT_EQ(soa::particle_count(system), 0U);
}

TEST(test_particle_system, add_particle_puts_each_value_in_its_own_vector){
    soa::particle_system system;
    soa::particle_values p = make_values(10.0, 2.0, 30.0, 40.0);
    p.vx = 5.0;
    p.vy = -6.0;

    soa::add_particle(system, p);
    ASSERT_EQ(soa::particle_count(system), 1U);
    EXPECT_EQ(system.mass.front(), 10.0);
    EXPECT_EQ(system.radius.front(), 2.0);
    EXPECT_EQ(system.x.front(), 30.0);
    EXPECT_EQ(system.y.front(), 40.0);
    EXPECT_EQ(system.vx.front(), 5.0);
    EXPECT_EQ(system.vy.front(), -6.0);
    EXPECT_EQ(system.ax.front(), 0.0);
    EXPECT_EQ(system.ay.front(), 0.0);
}

TEST(test_particle_system, add_particle_keeps_input_order){
    soa::particle_system system;
    soa::add_particle(system, make_values(1.0, 1.0, 10.0, 10.0));
    soa::add_particle(system, make_values(2.0, 1.0, 20.0, 20.0));
    soa::add_particle(system, make_values(3.0, 1.0, 30.0, 30.0));

    ASSERT_EQ(soa::particle_count(system), 3U);
    EXPECT_EQ(system.mass.front(), 1.0);
    EXPECT_EQ(system.mass.back(), 3.0);
    EXPECT_EQ(system.x.back(), 30.0);

}

// A vector that add_particle forgot to push to would shift its values against the others, so
// particle k would no longer line up across the vectors.
TEST(test_particle_system, all_vectors_always_have_the_same_length){
    soa::particle_system system;
    soa::add_particle(system, make_values(1.0, 1.0, 10.0, 10.0));
    soa::add_particle(system, make_values(2.0, 1.0, 20.0, 20.0));

    EXPECT_EQ(system.mass.size(), 2U);
    EXPECT_EQ(system.radius.size(), 2U);
    EXPECT_EQ(system.x.size(), 2U);
    EXPECT_EQ(system.y.size(), 2U);
    EXPECT_EQ(system.vx.size(), 2U);
    EXPECT_EQ(system.vy.size(), 2U);
    EXPECT_EQ(system.ax.size(), 2U);
    EXPECT_EQ(system.ay.size(), 2U);
    EXPECT_EQ(system.id.size(), 2U);
}

TEST(test_particle_system, add_particle_gives_consecutive_ids) {
    soa::particle_system system;
    soa::add_particle(system, make_values(1.0, 1.0, 10.0, 10.0));
    soa::add_particle(system, make_values(2.0, 1.0, 20.0, 20.0));
    soa::add_particle(system, make_values(3.0, 1.0, 30.0, 30.0));
    std::vector<std::size_t> const expected_ids{0, 1, 2};
    EXPECT_EQ(system.id, expected_ids);
}

// from_records and to_records: SOA <-> the common parser/writer format
TEST(test_particle_system, from_records_keeps_values_and_ids) {
    std::vector<common::particle_record> const records{
        common::particle_record{0, 10.0, 2.0, common::point{30.0, 40.0}, common::vec2d{1.0, -1.0}},
        common::particle_record{3, 5.0, 1.0, common::point{60.0, 20.0}, common::vec2d{0.5, 2.0}}, // id 3: input lines 1-2 were discarded
    };
    soa::particle_system const system = soa::from_records(records);
    std::vector<std::size_t> const expected_ids{0, 3};
    EXPECT_EQ(system.id, expected_ids); // the parser's ids, gap included
    EXPECT_EQ(system.mass.at(1), 5.0);
    EXPECT_EQ(system.radius.at(1), 1.0);
    EXPECT_EQ(system.x.at(1), 60.0);
    EXPECT_EQ(system.y.at(1), 20.0);
    EXPECT_EQ(system.vx.at(1), 0.5);
    EXPECT_EQ(system.vy.at(1), 2.0);
    EXPECT_EQ(system.ax.at(1), 0.0);
}

TEST(test_particle_system, to_records_round_trip_gives_the_same_records) {
    std::vector<common::particle_record> const records{
        common::particle_record{2, 7.0, 1.5, common::point{11.0, 12.0}, common::vec2d{-3.0, 4.0}},
        common::particle_record{5, 9.0, 0.5, common::point{21.0, 22.0}, common::vec2d{6.0, -7.0}},
    };
    std::vector<common::particle_record> const back = soa::to_records(soa::from_records(records));
    ASSERT_EQ(back.size(), records.size());
    for (auto && [got, want] : std::views::zip(back, records)) {
        EXPECT_EQ(got.id, want.id);
        EXPECT_EQ(got.mass, want.mass);
        EXPECT_EQ(got.radius, want.radius);
        EXPECT_EQ(got.pos.x, want.pos.x);
        EXPECT_EQ(got.pos.y, want.pos.y);
        EXPECT_EQ(got.vel.x, want.vel.x);
        EXPECT_EQ(got.vel.y, want.vel.y);
    }
}

TEST(test_particle_system, empty_records_give_an_empty_system) {
    EXPECT_EQ(soa::particle_count(soa::from_records({})), 0U);
    EXPECT_TRUE(soa::to_records(soa::particle_system{}).empty());
}
