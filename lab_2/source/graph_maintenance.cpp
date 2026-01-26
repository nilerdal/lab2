#include "graph_maintenance.h"

void register_nodes(DiGraph& D, std::vector<NodeDescription> const &nodes){
    for(NodeDescription nd : nodes){
        if(nd.position_information_valid){
            D.add_node_carelessly(nd.id, nd.x_pos, nd.y_pos);
        }   
        else{
            D.add_node_carelessly(nd.id);
        }
    }
}

void register_edges(DiGraph& D, std::vector<std::pair<std::int32_t, std::int32_t>> const &edges){
    for(auto edge : edges){
        D.add_edge(edge.first, edge.second);
    }
}

void register_edges_parallel(DiGraph& D, std::vector<std::pair<std::int32_t, std::int32_t>> const &edges){
    #pragma omp parallel for schedule(static)
        for (size_t i = 0; i < edges.size(); ++i) {

            auto [src_id, tgt_id] = edges[i];

            Node* src = D.get_node_by_id(src_id);
            Node* tgt = D.get_node_by_id(tgt_id);
            if (src == tgt) {
                omp_set_lock(&src->lck);
                src->add_out_edge(tgt);
                src->add_in_edge(src); // self-loop
                omp_unset_lock(&src->lck);
            }
            else if (src->get_id() < tgt->get_id()) {
                omp_set_lock(&src->lck);
                omp_set_lock(&tgt->lck);

                src->add_out_edge(tgt);
                tgt->add_in_edge(src);

                omp_unset_lock(&tgt->lck);
                omp_unset_lock(&src->lck);
            }
            else {
                omp_set_lock(&tgt->lck);
                omp_set_lock(&src->lck);

                src->add_out_edge(tgt);
                tgt->add_in_edge(src);

                omp_unset_lock(&src->lck);
                omp_unset_lock(&tgt->lck);
            }
        }
}

void delete_nodes(DiGraph& D, std::vector<std::int32_t> const &nodes){
    for(auto node_id: nodes){
        Node* node_ptr = D.get_node_by_id(node_id);
        // delete outgoing edges
        for(auto target_ptr : node_ptr->out_edges){
            // Erase incoming edge from node
            for (std::vector<Node*>::iterator it = target_ptr->in_edges.begin(); it != target_ptr->in_edges.end(); ){
                if (*it == node_ptr)
                    it = target_ptr->in_edges.erase(it);
                else
                    ++it;
            }
        }
        // delete incoming edges
        for(auto source_ptr : node_ptr->in_edges){
            // Erase outgoing edge to node
            for (std::vector<Node*>::iterator it = source_ptr->out_edges.begin(); it != source_ptr->out_edges.end(); ){
                if (*it == node_ptr)
                    it = source_ptr->out_edges.erase(it);
                else
                    ++it;
            }
        }
        // delete node
        D.node_map.erase(node_id);
        delete node_ptr;
    }
}

void delete_nodes_parallel(DiGraph& D, std::vector<std::int32_t> const &nodes){
    std::vector<Node*> nodes_to_delete;
    nodes_to_delete.reserve(nodes.size());
    for (auto node_id : nodes) {
        nodes_to_delete.push_back(D.node_map[node_id]);
    }


        #pragma omp parallel for schedule(dynamic)
            for (std::size_t i = 0; i < nodes_to_delete.size(); ++i) {
            Node* n = nodes_to_delete[i];


            for (Node* in_node : n->get_in_edges()) {
                omp_set_lock(&in_node->lck);
                auto &out_edges = in_node->out_edges;
                out_edges.erase(std::remove(out_edges.begin(), out_edges.end(), n), out_edges.end());
                omp_unset_lock(&in_node->lck);
            }


            for (Node* out_node : n->get_out_edges()) {
                omp_set_lock(&out_node->lck);
                auto &in_edges = out_node->in_edges;
                in_edges.erase(std::remove(in_edges.begin(), in_edges.end(), n), in_edges.end());
                omp_unset_lock(&out_node->lck);
            }


            omp_set_lock(&n->lck);
            n->in_edges.clear();
            n->out_edges.clear();
            omp_unset_lock(&n->lck);
        }


    #pragma omp parallel for schedule(dynamic)
        for (std::size_t i = 0; i < nodes_to_delete.size(); ++i) {
            delete nodes_to_delete[i];
        }

        for (auto node_id : nodes) {
            D.node_map.erase(node_id);
        }
}