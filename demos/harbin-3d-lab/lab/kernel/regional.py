"""Connected, bounded-demand SKATER-style regionalisation for a small graph.

Enumerates cuts of the attribute-weighted minimum spanning tree. The result is
optimal within that tree's partitions, not over all partitions of the road graph.
"""
from itertools import combinations
import networkx as nx
import numpy as np


def regionise(case, k=3, lower_ratio=.5, upper_ratio=1.5):
    zones = case["zones"]
    ids = [z["id"] for z in zones]
    features = np.array([z["features"] for z in zones], dtype=float)
    scale = features.std(axis=0)
    scale[scale < 1e-12] = 1.0
    standard = (features - features.mean(axis=0)) / scale
    lookup = {z: p for p, z in enumerate(ids)}
    demand = {z["id"]: float(z["demand_total"]) for z in zones}
    graph = nx.Graph()
    graph.add_nodes_from(ids)
    for u, v in case["adjacency"]:
        distance = float(np.sum((standard[lookup[u]]-standard[lookup[v]])**2))
        graph.add_edge(u, v, weight=distance)
    if not nx.is_connected(graph):
        raise ValueError("基础单元邻接图不连通；不得凭空补连接边。")
    if not 1 <= k <= len(ids):
        raise ValueError("大区数超出基础单元数量。")
    tree = nx.minimum_spanning_tree(graph, weight="weight")
    edges = sorted(tree.edges(), key=lambda edge: tuple(str(x) for x in edge))
    average = sum(demand.values()) / k
    lower, upper = lower_ratio*average, upper_ratio*average
    best = None
    examined = 0
    feasible = 0
    for cuts in combinations(edges, k-1):
        examined += 1
        candidate = tree.copy()
        candidate.remove_edges_from(cuts)
        parts = [sorted(part, key=str) for part in nx.connected_components(candidate)]
        parts.sort(key=lambda part: str(part[0]))
        amounts = [sum(demand[z] for z in part) for part in parts]
        if any(x < lower-1e-9 or x > upper+1e-9 for x in amounts):
            continue
        feasible += 1
        heterogeneity = 0.
        for part in parts:
            matrix = standard[[lookup[z] for z in part]]
            heterogeneity += float(np.sum((matrix-matrix.mean(axis=0))**2))
        signature = tuple(tuple(str(z) for z in part) for part in parts)
        rank = (heterogeneity, signature)
        if best is None or rank < best[0]:
            best = (rank, parts, amounts, cuts)
    if best is None:
        raise ValueError("没有满足需求规模上下界的树切分；阈值未自动放宽。")
    _, parts, amounts, cuts = best
    mapping = {z: a for a, part in enumerate(parts) for z in part}
    if set(mapping) != set(ids) or len(mapping) != len(ids):
        raise AssertionError("区划覆盖或唯一归属失败。")
    if any(not nx.is_connected(graph.subgraph(part)) for part in parts):
        raise AssertionError("区划连通检查失败。")
    case["regions"] = mapping
    result = {
        "method": "attribute MST + exhaustive K-1 tree cuts",
        "k": k, "mapping": mapping, "parts": parts,
        "region_demand": amounts, "lower": lower, "upper": upper,
        "objective": best[0][0], "cuts": [list(e) for e in cuts],
        "tree_edges": [list(e) for e in edges],
        "examined": examined, "feasible_partitions": feasible,
        "features_mean": features.mean(axis=0).tolist(), "features_scale": scale.tolist(),
        "coverage": True, "unique_membership": True, "connected": True,
        "optimality_scope": "fixed MST only; partition fixed in subsequent planning",
    }
    case["regionalisation"] = result
    return result


def directed_times(case):
    graph = nx.DiGraph()
    graph.add_nodes_from(z["id"] for z in case["zones"])
    for edge in case["roads"]:
        graph.add_edge(edge["u"], edge["v"], weight=float(edge["minutes"])/60.)
    return {
        origin: dict(nx.single_source_dijkstra_path_length(graph, origin, weight="weight"))
        for origin in graph.nodes
    }
