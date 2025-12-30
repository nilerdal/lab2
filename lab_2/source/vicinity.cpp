#include "vicinity.h"
#include "metrics.h"
#include <omp.h>

[[nodiscard]] std::vector<Node*> find_nodes_in_vicinity(const std::vector<Node*>& nodes, double center_pos_x, double center_pos_y, double radius){
    std::vector<Node*> vicinity_nodes;
    for (auto node : nodes){
        double dist = euclidean_distance(node->x_pos, node->y_pos, center_pos_x, center_pos_y);
        if(dist<=radius){
            vicinity_nodes.push_back(node);
        }
    }
    return vicinity_nodes;
}

[[nodiscard]] std::vector<Node*> parallel_find_nodes_in_vicinity(const std::vector<Node*>& nodes, double center_pos_x, double center_pos_y, double radius){
    std::vector<Node*> vicinity_nodes;
    #pragma omp parallel for
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        Node* node = nodes[i];
        double dist = euclidean_distance(node->x_pos, node->y_pos, center_pos_x, center_pos_y);
        if (dist <= radius) {
            #pragma omp critical
                vicinity_nodes.push_back(node);
        }
    }
    return vicinity_nodes;
}

