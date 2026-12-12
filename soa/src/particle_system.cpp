#include "particle_system.hpp"
#include "particle_record.hpp"
#include "point.hpp"
#include "vector.hpp"

#include <cstddef>
#include <ranges> // std::views::zip
#include <vector>


namespace soa {

    void add_particle(particle_system & system, particle_values const & p){
        system.id.push_back(particle_count(system));
        system.mass.push_back(p.mass);
        system.radius.push_back(p.radius);
        system.x.push_back(p.x);
        system.y.push_back(p.y);
        system.vx.push_back(p.vx);
        system.vy.push_back(p.vy);
        system.ax.push_back(0.0);
        system.ay.push_back(0.0);
    }

    std::size_t particle_count(particle_system const & system) {
        return system.mass.size();
    }

    particle_system from_records(std::vector<common::particle_record> const & records) {
        particle_system system;
        for (common::particle_record const & record : records) {
            add_particle(system, particle_values{record.mass, record.radius, record.pos.x, record.pos.y, record.vel.x, record.vel.y});
            system.id.back() = record.id; // add_particle numbered it by position; keep the parser's id
        }
        return system;
    }

    std::vector<common::particle_record> to_records(particle_system const & system) {
        std::vector<common::particle_record> records;
        records.reserve(particle_count(system));
        for (auto && [id, m, r, x, y, vx, vy] :
             std::views::zip(system.id, system.mass, system.radius, system.x, system.y, system.vx, system.vy)) {
            records.push_back(common::particle_record{id, m, r, common::point{x, y}, common::vec2d{vx, vy}});
        }
        return records;
    }

}
