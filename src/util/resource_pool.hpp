#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace engine{
    template<typename T>
    struct Handle{
        static constexpr uint16_t invalid = 0xFFFF;
        uint16_t index = invalid;
        uint16_t generation = 0;
        bool valid() const { return index != invalid; }
        bool operator==(const Handle&) const = default;
    };

    template<typename T>
    class ResourcePool{
        public:
        struct Spot{
            T resource;
            uint16_t generation;
            bool active;
        };

        static constexpr size_t maxSpots = Handle<T>::invalid;
        
        Handle<T> add(T&& resource){
            uint16_t index;
            if(!freeIndices.empty()){
                index = freeIndices.back();
                freeIndices.pop_back();
                spots[index].resource = std::move(resource);
                spots[index].active = true;
            }else{
                if(spots.size() >= maxSpots){
                    return {};
                }
                index = static_cast<uint16_t>(spots.size());
                spots.push_back({std::move(resource), 0, true});
            }
            version++;
            return { index, spots[index].generation };
        }

        T* get(uint16_t index){
            if(index >= spots.size()){
                return nullptr;
            }
            Spot& s = spots[index];
            return s.active ? &s.resource : nullptr;
        }

        size_t size() const{
            return spots.size();
        }

        T* get(Handle<T> h){
            if(h.index >= spots.size()){
                return nullptr;
            }
            Spot& s = spots[h.index];
            return (s.active && s.generation == h.generation) ? &s.resource : nullptr;
        }

        Handle<T> handleAt(uint16_t index) const{
            if(index >= spots.size() || !spots[index].active){
                return {};
            }
            return { index, spots[index].generation };
        }

        void remove(Handle<T> h){
            if(get(h)){
                spots[h.index].active = false;
                spots[h.index].generation++;
                freeIndices.push_back(h.index);
                version++;
            }
        }

        void clear(){
            spots.clear();
            freeIndices.clear();
            version++;
        }

        uint32_t currentVersion() const{
            return version;
        }

        private:
        std::vector<Spot> spots;
        std::vector<uint16_t> freeIndices;
        uint32_t version = 0;
    };
}