#include "metrics.h"
#include <omp.h>
#include <cmath>



[[nodiscard]] double euclidean_distance(const Node* const A , const Node* const B) {
    return euclidean_distance(A->x_pos, A->y_pos, B->x_pos, B->y_pos);
}

[[nodiscard]] double euclidean_distance(const Node* const A , double B_pos_x, double B_pos_y){
    return euclidean_distance(A->x_pos, A->y_pos, B_pos_x, B_pos_y);
}

[[nodiscard]] double euclidean_distance(double A_pos_x, double A_pos_y , double B_pos_x, double B_pos_y){
    return std::sqrt((A_pos_x-B_pos_x)*(A_pos_x-B_pos_x) + (A_pos_y-B_pos_y)*(A_pos_y-B_pos_y));
}


[[nodiscard]] double get_total_edge_length(const std::vector<Node*>& nodes){
    double sum = 0.0;
    for(const Node* node : nodes){
        for(auto edge : node->out_edges){
            sum += euclidean_distance(node, edge);
        }
    } 
    return sum;
}

[[nodiscard]] double openmp_get_total_edge_length(const std::vector<Node*>& nodes){
    double sum = 0.0;
    #pragma omp parallel for reduction(+:total)
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const Node* node = nodes[i];
        for (const Node* neighbor : node->out_edges) {
            sum += euclidean_distance(node, neighbor);
        }
    }
    return sum;
}