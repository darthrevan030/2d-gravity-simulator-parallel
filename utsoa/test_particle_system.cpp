#include "particle_system.hpp"
#include "particle_record.hpp" // common::particle_record
#include "point.hpp" // common::point
#include "vector.hpp" // common::vec2d
#include <gtest/gtest.h>
#include <cstddef>
#include <vector>
#include <ranges> //std::views::zip

namespace{
    
    // build the value of one particle (velocity =0)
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
// these tests are for storage particles correctly 

// test 1: brand new system with no particles in it
TEST(test_particle_system, new_system_is_empty) {
    soa::particle_system const system;
    EXPECT_EQ(soa::particle_count(system), 0U); // U: unsigned, int:0; new system has zero particles
}

// test 2: add_particle puts each of the 6 input values into the right vector
TEST(test_particle_system, add_particle_puts_each_value_in_its_own_vector){
    soa::particle_system system; // empyt not const bc about to add to it
    soa::particle_values p = make_values(10.0, 2.0, 30.0, 40.0);
    p.vx = 5.0; // x velocity = 5
    p.vy = -6.0; // y velocity = -6

    soa:add_particle(system, p); // Add partile to system
    ASSERT_EQ(soa::particle_count(system), 1U); // must be exactly one particle, ASSERT stop the test if not 
    EXPECT_EQ(system.mass.front(), 10.0); // first value in the vector; mass = 10;
    EXPECT_EQ(system.radius.front(), 2.0); // vector holds radius=2
    EXPECT_EQ(system.x.front(), 30.0); // x pos 30
    EXPECT_EQ(system.y.front(), 40.0); // y pos 40
    EXPECT_EQ(system.vx.front(), 5.0); // x velocity=5
    EXPECT_EQ(system.vy.front(), -6.0); // y velocity = -6
    EXPECT_EQ(system.ax.front(), 0.0); 
    EXPECT_EQ(system.ay.front(), 0.0);
}

// test 3: particle stays in the order they were added aka position vetors=id
TEST(test_particle_system, add_particle_keeps_input_order){
    soa::particle_system system; 
    soa::add_particle(system, make_values(1.0, 1.0, 10.0, 10.0)); // first particle added: mass 1 --> id 0
    soa::add_particle(system, make_values(2.0, 1.0, 20.0, 20.0)); // second particle added: mass 2 --> id 1
    soa::add_particle(system, make_values(3.0, 1.0, 30.0, 30.0)); // first particlt added: mass 3 --> 2

    ASSERT_EQ(soa::particle_count(system), 3U); 
    EXPECT_EQ(system.mass.front(), 1.0); // first value in the vector is frist particle added (mass 1_)
    EXPECT_EQ(system.mass.back(), 3.0); // last value is last particle added at the end
    EXPECT_EQ(system.x.back(), 30.0); // check second vector, x is the third particle's x, 30

}

//Test 4: all 8 vectors are always the same length; growing and shrinking together
TEST(test_particle_system, all_vectors_always_have_the_same_length){
    // add all particles
    soa::particle_system system;
    soa::add_particle(system, make_values(1.0, 1.0, 10.0, 10.0)); // particle 1
    soa::add_particle(system, make_values(2.0, 1.0, 20.0, 20.0)); // particle 2
 
    // each vector can hold 2 values
    EXPECT_EQ(system.mass.size(), 2U);   // .size() = how many values the vector holds; each vector must hold 2
    EXPECT_EQ(system.radius.size(), 2U);  
    EXPECT_EQ(system.x.size(), 2U);
    EXPECT_EQ(system.y.size(), 2U);
    EXPECT_EQ(system.vx.size(), 2U);
    EXPECT_EQ(system.vy.size(), 2U);
    EXPECT_EQ(system.ax.size(), 2U);
    EXPECT_EQ(system.ay.size(), 2U);
    /*
    if add_particle didn't push_back for some vector, that vector would hold fewer values for the others
    particle k would no longer line up across the vectors and the simulation would slightly mix up particles... to mitigate:
    this test catches this. acceleration must grow too, even though they start at 0 the 8th and last vector
    */

    EXPECT_EQ(system.id.size(), 2U); // the new id vector grows too
}

// test 5: every particle gets the next id, in the order it was added
TEST(test_particle_system, add_particle_gives_consecutive_ids) {
    soa::particle_system system;
    soa::add_particle(system, make_values(1.0, 1.0, 10.0, 10.0)); // id 0
    soa::add_particle(system, make_values(2.0, 1.0, 20.0, 20.0)); // id 1
    soa::add_particle(system, make_values(3.0, 1.0, 30.0, 30.0)); // id 2
    std::vector<std::size_t> const expected_ids{0, 1, 2};         // what the id vector should hold
    EXPECT_EQ(system.id, expected_ids);                           // compares the whole vector at once
}

// from_records and to_records: SOA <-> the common parser/writer format
// test 6: records become vectors, keeping every value and the parser's ids
TEST(test_particle_system, from_records_keeps_values_and_ids) {
    std::vector<common::particle_record> const records{
        common::particle_record{0, 10.0, 2.0, common::point{30.0, 40.0}, common::vec2d{1.0, -1.0}}, // id 0
        common::particle_record{3, 5.0, 1.0, common::point{60.0, 20.0}, common::vec2d{0.5, 2.0}}, // id 3: lines 1-2 were discarded
    };
    soa::particle_system const system = soa::from_records(records);
    std::vector<std::size_t> const expected_ids{0, 3};
    EXPECT_EQ(system.id, expected_ids); // the parser's ids, gap included
    EXPECT_EQ(system.mass.at(1), 5.0); // second record's values in position 1 of every vector
    EXPECT_EQ(system.radius.at(1), 1.0);
    EXPECT_EQ(system.x.at(1), 60.0);
    EXPECT_EQ(system.y.at(1), 20.0);
    EXPECT_EQ(system.vx.at(1), 0.5);
    EXPECT_EQ(system.vy.at(1), 2.0);
    EXPECT_EQ(system.ax.at(1), 0.0); // accelerations start at zero
}

// test 7: vectors --> records --> vectors gives back exactly what went in
TEST(test_particle_system, to_records_round_trip_gives_the_same_records) {
    std::vector<common::particle_record> const records{
        common::particle_record{2, 7.0, 1.5, common::point{11.0, 12.0}, common::vec2d{-3.0, 4.0}},
        common::particle_record{5, 9.0, 0.5, common::point{21.0, 22.0}, common::vec2d{6.0, -7.0}},
    };
    std::vector<common::particle_record> const back = soa::to_records(soa::from_records(records));
    ASSERT_EQ(back.size(), records.size()); // nothing lost or added
    for (auto && [got, want] : std::views::zip(back, records)) { // compare record by record
        EXPECT_EQ(got.id, want.id);
        EXPECT_EQ(got.mass, want.mass);
        EXPECT_EQ(got.radius, want.radius);
        EXPECT_EQ(got.pos.x, want.pos.x);
        EXPECT_EQ(got.pos.y, want.pos.y);
        EXPECT_EQ(got.vel.x, want.vel.x);
        EXPECT_EQ(got.vel.y, want.vel.y);
    }
}

// test 8: nothing in, nothing out
TEST(test_particle_system, empty_records_give_an_empty_system) {
    EXPECT_EQ(soa::particle_count(soa::from_records({})), 0U); // no records --> no particles
    EXPECT_TRUE(soa::to_records(soa::particle_system{}).empty()); // no particles --> no records
}