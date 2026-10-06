"""Regression tests for corrected fluid-capacity model (no external data needed)."""
import unittest
import numpy as np
from scipy.sparse import csr_matrix
from scipy.sparse.csgraph import dijkstra
from recalc_prepare import directions, allowed
from recalc_solve import Model, audit, cases, precheck
from solve_audit import audit_solution


def toy(group="taxi", demand=10., energy=12., reachable=True):
    return {
        "metadata": {"max_minutes": 18., "bin_hours": 4},
        "params": {"service_thresholds": {"theta_N": 1., "theta_E": 1.,
                    "theta_taxi": 1., "theta_municipal": 1., "theta_corporate": 1.},
                    "high_power_share_min": 0., "p_min_taxi": 45},
        "groups": {group: {"kwh_per_request": energy, "profile": [1.,0.,0.,0.,0.,0.]}},
        "zones": [{"id": 0, "region": 0, "daily_requests": {group: demand}}],
        "sites": [{"id": "test-site", "region": 1, "base_parking": True, "feeder": 0}],
        "reach_all": [[[0, 2.]]] if reachable else [[]],
    }


class CapacityTests(unittest.TestCase):
    def solve(self, data, mode="required"):
        m = Model(data, cases(data, "expanded"), mode)
        r, log = m.solve(10)
        return m, r, log

    def test_fast_demand_requires_fast_gun_without_fast_share_rule(self):
        m, r, _ = self.solve(toy())
        self.assertEqual(r.status, 0)
        self.assertEqual(round(r.x[m.keys["n",0,"fast"]]), 1)
        self.assertEqual(round(r.x[m.keys["n",0,"slow"]]), 0)
        check, plan, _ = audit(m,r.x)
        self.assertTrue(check["passed"])
        self.assertAlmostEqual(plan["request_service_rate"], 1.)
        self.assertAlmostEqual(plan["cross_region_requests_per_day"]["0->1"], 10.)

    def test_fast_cannot_borrow_twenty_slow_guns(self):
        data = toy()
        m = Model(data,cases(data,"expanded"),"required")
        m.up[m.keys["n",0,"fast"]] = 0
        r, _ = m.solve(10)
        self.assertEqual(r.status, 2)

    def test_municipal_uses_40kwh_not_uniform_18(self):
        data = toy("municipal", 1, 40)
        m, r, _ = self.solve(data)
        self.assertEqual(r.status, 0)
        # One 7-kW gun cannot deliver 40 kWh in a four-hour bin.
        self.assertEqual(round(r.x[m.keys["n",0,"slow"]]), 2)
        check, plan, _ = audit(m,r.x)
        self.assertTrue(check["passed"])
        self.assertAlmostEqual(plan["delivered_kwh_per_day"],40.)

    def test_unreachable_demand_not_removed(self):
        data = toy(reachable=False)
        b = cases(data,"expanded")
        self.assertEqual(sum(x["D"] for x in b),10.)
        self.assertTrue(precheck(data,b)["infeasibility_certificates"])
        _,r,_ = self.solve(data)
        self.assertEqual(r.status,2)
        m,r,_ = self.solve(data,"diagnostic")
        check,plan,_ = audit(m,r.x)
        self.assertTrue(check["passed"])
        self.assertEqual(plan["request_service_rate"],0.)
        self.assertFalse(plan["meets_original_service_targets"])

    def test_energy_target_can_bind_above_request_target(self):
        data = toy("private",10,18)
        data["params"]["service_thresholds"]["theta_N"] = 0
        m,r,_ = self.solve(data)
        check,plan,_ = audit(m,r.x)
        self.assertTrue(check["passed"])
        self.assertAlmostEqual(plan["energy_service_rate"],1.)

    def test_demand_conservation_and_nonnegative_residual(self):
        m,r,_ = self.solve(toy())
        x = r.x.copy()
        x[m.u[0]] = 1
        check,_,_ = audit(m,x)
        self.assertIn("demand_conservation",check["errors"])

    def test_independent_capacity_check_does_not_trust_matrix(self):
        m,r,_ = self.solve(toy())
        x = r.x.copy()
        x[m.keys["n",0,"fast"]] = 0
        x[m.keys["n",0,"slow"]] = 1
        # Deliberately remove all algebraic constraints: physical check still fails.
        m.A = csr_matrix(m.A.shape)
        m.rlo = [-np.inf]*len(m.rlo)
        m.rup = [np.inf]*len(m.rup)
        check,_,_ = audit(m,x)
        self.assertIn("typed_capacity",check["errors"])

    def test_nan_rejected(self):
        m,r,_ = self.solve(toy())
        r.x[0] = np.nan
        self.assertFalse(audit(m,r.x)[0]["passed"])

    def test_gun_integrality_rejected(self):
        m,r,_ = self.solve(toy())
        r.x[m.keys["n",0,"fast"]] = 1.2
        self.assertIn("noninteger_construction",audit(m,r.x)[0]["errors"])

    def test_aggregation_retains_unassigned_region_and_denominator(self):
        data = toy()
        data["zones"].append({"id":1,"region":-1,"daily_requests":{"taxi":7.}})
        data["reach_all"].append([])
        b=cases(data,"expanded")
        self.assertEqual(sum(x["D"] for x in b),17.)
        self.assertEqual({x["region"] for x in b},{0,-1})

    def test_exact_candidate_set_aggregation(self):
        data=toy()
        data["zones"].append({"id":1,"region":0,"daily_requests":{"taxi":7.}})
        data["reach_all"].append([[0,3.]])
        b=cases(data,"expanded")
        self.assertEqual(len(b),1)
        self.assertEqual(b[0]["D"],17.)
        self.assertEqual(b[0]["zone_ids"],[0,1])

    def test_candidate_pool_filter_does_not_filter_demand(self):
        data=toy()
        data["sites"][0]["base_parking"] = False
        self.assertEqual(cases(data,"parking")[0]["sites"],[])
        self.assertEqual(cases(data,"expanded")[0]["sites"],[0])
        self.assertEqual(cases(data,"parking")[0]["D"],10.)

    def test_legacy_matrix_audit_cannot_certify_physics(self):
        report=audit_solution(csr_matrix([[1.]]),np.array([1.]),[0.],[2.],
                              ["test"],[0.],[2.],[1])
        self.assertTrue(report["matrix_feasible"])
        self.assertFalse(report["feasible"])

    def test_legacy_nan_is_not_a_pass(self):
        report=audit_solution(csr_matrix([[1.]]),np.array([np.nan]),[0.],[2.],
                              ["test"],[0.],[2.],[1])
        self.assertFalse(report["feasible"])

    def test_energy_target_failure_is_flagged_independently(self):
        data=toy("private",10,18)
        data["params"]["service_thresholds"]["theta_N"]=0
        m=Model(data,cases(data,"expanded"),"required")
        x=np.zeros(len(m.lo)); x[m.u[0]]=10
        m.A=csr_matrix(m.A.shape)
        m.rlo=[-np.inf]*len(m.rlo); m.rup=[np.inf]*len(m.rup)
        check,plan,_=audit(m,x)
        self.assertIn("service_target",check["errors"])
        self.assertFalse(plan["meets_original_service_targets"])


class RoutingTests(unittest.TestCase):
    def test_reverse_oneway(self):
        self.assertEqual(directions({"oneway":"-1"}),(-1,))

    def test_explicit_two_way_overrides_motorway_default(self):
        self.assertEqual(directions({"highway":"motorway","oneway":"no"}),(1,-1))

    def test_roundabout_default(self):
        self.assertEqual(directions({"junction":"roundabout"}),(1,))

    def test_access_specificity(self):
        self.assertFalse(allowed({"highway":"service","access":"private"}))
        self.assertTrue(allowed({"highway":"service","access":"private","motorcar":"yes"}))
        self.assertFalse(allowed({"highway":"footway","motorcar":"yes"}))

    def test_incoming_path_is_not_outgoing_path(self):
        graph=csr_matrix(([2.,5.],([0,1],[1,2])),shape=(3,3))
        wrong=dijkstra(graph,directed=True,indices=2)
        incoming=dijkstra(graph.T.tocsr(),directed=True,indices=2)
        self.assertTrue(np.isinf(wrong[0]))
        self.assertEqual(incoming[0],7.)
        self.assertTrue(np.isinf(dijkstra(graph.T.tocsr(),directed=True,indices=0)[2]))


if __name__ == "__main__":
    unittest.main(verbosity=2)
