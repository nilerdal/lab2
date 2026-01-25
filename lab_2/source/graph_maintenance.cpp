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

    for (std::size_t i = 0; i < edges.size(); ++i) {
        const std::int32_t bir = edges[i].first;
        const std::int32_t iki = edges[i].second;

        Node& src_node = D.get_node(src_id);
        Node& dst_node = D.get_node(dst_id);


        if (src_id == dst_id) {

            omp_set_lock(&src_node.lck);
            src_node.out_edges.push_back(&src_node);
            src_node.in_edges.push_back(&src_node);
            omp_unset_lock(&src_node.lck);

        } else {

            Node* first_node  = (src_id < dst_id) ? &src_node : &dst_node;
            Node* second_node = (src_id < dst_id) ? &dst_node : &src_node;

            omp_set_lock(&first_node->lck);
            omp_set_lock(&second_node->lck);

            src_node.out_edges.push_back(&dst_node);
            dst_node.in_edges.push_back(&src_node);

            omp_unset_lock(&second_node->lck);
            omp_unset_lock(&first_node->lck);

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

    std::unordered_set<std::int32_t> to_delete(nodes.begin(), nodes.end());



    auto all_nodes = D.get_all_nodes();

    for (std::size_t i = 0; i < all_nodes.size(); ++i) {
        Node* n = all_nodes[i];
        const std::int32_t nid = n->id;

        omp_set_lock(&n->lck);
        auto& out = n->out_edges;
        for (auto it = out.begin(); it != out.end(); ) {
            if (to_delete.count(*it)) {
                it = out.erase(it);
            } else {
                ++it;
            }
        }

        omp_unset_lock(&n->lck);
        omp_set_lock(&n->lck);
        auto& in = n->in_edges;
        for (auto it = in.begin(); it != in.end(); ) {
            if (to_delete.count(*it)) {
                it = in.erase(it);
            } else {
                ++it;
            }
        }
        omp_unset_lock(&n->lck);
    }
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const std::int32_t nid = nodes[i];

        Node* n = D.get_node(nid);
        omp_set_lock(&n->lck);
        omp_unset_lock(&n->lck);

        delete n;

    }
    omp_set_lock(&D.lck);
    for (std::int32_t nid : nodes) {
        D.node_map.erase(nid);
    }
    omp_unset_lock(&D.lck);
}