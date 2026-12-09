// SPDX-License-Identifier: GPL-3.0-or-later

// Exploded views: the occurrences of an assembly moved apart, to show how it goes together.

#include <lcad/document/Document.h>

#include <lcad/kernel/Measure.h>

#include <map>
#include <optional>

namespace lcad::document {

namespace {

// A box that grows to take in others.
struct Extent {
    std::optional<kernel::BoundingBox> box;

    void take(const kernel::BoundingBox& other) {
        if (!box.has_value()) {
            box = other;
            return;
        }
        box->min = {std::min(box->min.x, other.min.x), std::min(box->min.y, other.min.y),
                    std::min(box->min.z, other.min.z)};
        box->max = {std::max(box->max.x, other.max.x), std::max(box->max.y, other.max.y),
                    std::max(box->max.z, other.max.z)};
    }
    [[nodiscard]] kernel::Point middle() const {
        return {(box->min.x + box->max.x) / 2.0, (box->min.y + box->max.y) / 2.0,
                (box->min.z + box->max.z) / 2.0};
    }
};

} // namespace

std::vector<Instance> explodedInstances(const Document& document, double factor,
                                        ExplodeDirection direction) {
    std::vector<Instance> instances = document.instances();
    if (factor == 0.0) {
        return instances;
    }
    // How far each occurrence of the root reaches, with all inside it, and everything shown.
    std::map<ObjectId, Extent> parts;
    Extent everything;
    for (const Instance& instance : instances) {
        if (!instance.visible) {
            continue;
        }
        for (const Body& body : document.bodies()) {
            if (body.component != instance.component || body.shape.isNull() || !body.visible) {
                continue;
            }
            const auto box = kernel::boundingBox(kernel::placed(body.shape, instance.placement));
            if (!box.has_value()) {
                continue;
            }
            everything.take(*box);
            if (!instance.path.empty()) {
                parts[instance.path.front()].take(*box);
            }
        }
    }
    if (!everything.box.has_value()) {
        return instances;
    }
    const kernel::Point middle = everything.middle();
    std::map<ObjectId, kernel::Vector> moves;
    for (const auto& [occurrence, extent] : parts) {
        const kernel::Point own = extent.middle();
        kernel::Vector away{own.x - middle.x, own.y - middle.y, own.z - middle.z};
        switch (direction) {
        case ExplodeDirection::Outward:
            break;
        case ExplodeDirection::X:
            away = {away.x, 0.0, 0.0};
            break;
        case ExplodeDirection::Y:
            away = {0.0, away.y, 0.0};
            break;
        case ExplodeDirection::Z:
            away = {0.0, 0.0, away.z};
            break;
        }
        moves[occurrence] = {away.x * factor, away.y * factor, away.z * factor};
    }
    for (Instance& instance : instances) {
        if (instance.path.empty()) {
            continue;
        }
        const auto found = moves.find(instance.path.front());
        if (found == moves.end()) {
            continue;
        }
        instance.placement.origin.x += found->second.x;
        instance.placement.origin.y += found->second.y;
        instance.placement.origin.z += found->second.z;
    }
    return instances;
}

} // namespace lcad::document
