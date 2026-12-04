#include "particle_system.hpp"
#include "particle_record.hpp" // common::particle_record
#include "point.hpp" // common::point: position of a record
#include "vector.hpp" // common::vec2d: velocity of a record

#include <cstddef>
#include <ranges> // std::views::zip: walk several vectors side by side
#include <vector> // std::vector


namespace soa {

    void add_particle(particle_system & system, particle_values const & p){
        system.id.push_back(particle_count(system)); // id=particle amount before this one (0,1,2...)
        system.mass.push_back(p.mass); // push_back adds one vaue at the end of the vector
        system.radius.push_back(p.radius);
        system.x.push_back(p.x);
        system.y.push_back(p.y);
        system.vx.push_back(p.vx);
        system.vy.push_back(p.vy);
        system.ax.push_back(0.0); // accelerations computed at every step
        system.ay.push_back(0.0);
    }

    std::size_t particle_count(particle_system const & system) {
        return system.mass.size(); // every vector has same legnth 
    }

    particle_system from_records(std::vector<common::particle_record> const & records) {
        particle_system system;  // starts empty
        for (common::particle_record const & record : records) { // one record per valid input line, in order
            add_particle(system, particle_values{record.mass, record.radius, record.pos.x, record.pos.y, record.vel.x, record.vel.y}); // copy its 6 values into the vectors
            system.id.back() = record.id; // keep the parser's id (gaps where lines were thrown away)
        }
        return system;    
    }

    std::vector<common::particle_record> to_records(particle_system const & system) {
        std::vector<common::particle_record> records; // starts empty
        records.reserve(particle_count(system)); // one record per particle, so make room once
        for (auto && [id, m, r, x, y, vx, vy] :
             std::views::zip(system.id, system.mass, system.radius, system.x, system.y, system.vx, system.vy)) {
            records.push_back(common::particle_record{id, m, r, common::point{x, y}, common::vec2d{vx, vy}}); // one particle
        }
        return records;
    }

}
