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

            // if target and source are the same node
			if (src == tgt) {

				// only one lock is needed because only this node is modified
                omp_set_lock(&src->lck);
				// adding the self-loop as both outgoing and incoming edge
                src->add_out_edge(tgt);
                src->add_in_edge(src);

				// unlock the node again
                omp_unset_lock(&src->lck);
            }
			// locks are always acquired in increasing order of node IDs to avoid deadlocks
            else if (src->get_id() < tgt->get_id()) {
				// lock the node with the smaller ID first
                omp_set_lock(&src->lck);

				 // then with the larger ID
                omp_set_lock(&tgt->lck);

				 // register the directed edge
                src->add_out_edge(tgt);
                tgt->add_in_edge(src);

				// release locks
                omp_unset_lock(&tgt->lck);
                omp_unset_lock(&src->lck);
            } else {
				// if src has the larger ID, lock target first to keep the same order
                omp_set_lock(&tgt->lck);
                omp_set_lock(&src->lck);

				// add the edge from source to target
                src->add_out_edge(tgt);
                tgt->add_in_edge(src);

				// release locks again
                omp_unset_lock(&src->lck);
                omp_unset_lock(&tgt->lck);
            }
        }

	/*
	- this function adds edges in parallel.
	- each node has a lock for its in and out edge lists to avoid data races.
	- when adding an edge between two nodes, locks are taken in ID order to prevent deadlocks.
	- self-loops only need one lock.
	- the outer loop over all edges is parallelized with static scheduling for even work distribution.
	- performance depends on the graph, which meanss that many edges sharing nodes can cause lock contention, while sparse graphs scale better.

	*/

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

    // remove all edges that are connected to the given nodes and then delete these nodes from the graph

    // collect all node pointers that should be deleted
    std::vector<Node*> nodes_to_delete;
    nodes_to_delete.reserve(nodes.size());
    for (auto node_id : nodes) {
        nodes_to_delete.push_back(D.node_map[node_id]);
    }

		// remove all incoming and outgoing edges in parallel
        #pragma omp parallel for schedule(dynamic)
            for (std::size_t i = 0; i < nodes_to_delete.size(); ++i) {
            Node* n = nodes_to_delete[i];

			// remove this node from the outgoing edges of all predecessor nodes
            for (Node* in_node : n->get_in_edges()) {

				// lock the neighbor before modifying its edge list
                omp_set_lock(&in_node->lck);
                auto &out_edges = in_node->out_edges;
                out_edges.erase(std::remove(out_edges.begin(), out_edges.end(), n), out_edges.end());

				// unlock the neighbor again
                omp_unset_lock(&in_node->lck);
            }

			// remove this node from the incoming edges of all successor nodes
            for (Node* out_node : n->get_out_edges()) {

				// lock the neighbor
                omp_set_lock(&out_node->lck);
                auto &in_edges = out_node->in_edges;
                in_edges.erase(std::remove(in_edges.begin(), in_edges.end(), n), in_edges.end());

				// unlock the neighbor again
                omp_unset_lock(&out_node->lck);
            }

			// clear the edge lists of the node itself
            omp_set_lock(&n->lck);
            n->in_edges.clear();
            n->out_edges.clear();
            omp_unset_lock(&n->lck);
        }

	// delete all node objects
    #pragma omp parallel for schedule(dynamic)
        for (std::size_t i = 0; i < nodes_to_delete.size(); ++i) {
            delete nodes_to_delete[i];
        }

		// remove the nodes from the node map
        for (auto node_id : nodes) {
            D.node_map.erase(node_id);
        }

	/*

	- the function deletes nodes in parallel.
	- each node has a lock to avoid data races when modifying edges.
	- locks are never held for more than one node at a time, so no deadlocks.
	- the loop over nodes is parallelized with dynamic scheduling.
	- nodes are deleted in parallel.
	- performance depends on the graph. so, dense graphs may slow down due to lock contention, sparse graphs scale better.
	*/

}