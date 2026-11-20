"""Attribution partitions include unavailable answers and guarded withdrawals."""
import unittest

from cache_diagnostics import attribute


class DiagnosticTests(unittest.TestCase):
    def test_disjoint_final_error_partition(self):
        choices = {str(i): '甲乙' for i in range(1, 6)}
        truth = dict(zip(choices, '甲丙甲乙甲'))
        before = dict(zip(choices, '乙甲乙乙甲'))
        picks = dict(zip(choices, '甲甲甲甲乙'))
        after = dict(picks)
        after['3'] = before['3']
        counts = attribute(choices, truth, before, after, picks)
        self.assertEqual(counts['actual_right'], 1)
        self.assertEqual(counts['wrong_truth_outside_choices'], 1)
        self.assertEqual(counts['wrong_in_choices_proposal_withdrawn'], 1)
        self.assertEqual(counts['wrong_in_choices_model_choice'], 2)
        self.assertEqual(counts['fixed'], 1)
        self.assertEqual(counts['regressed'], 2)

    def test_no_reply_has_no_fabricated_model_right_count(self):
        counts = attribute({'1': '甲乙', '2': '甲乙'}, {'1': '甲', '2': '丙'}, {'1': '乙', '2': '甲'}, {'1': '乙', '2': '甲'})
        self.assertNotIn('proposed_right', counts)
        self.assertEqual(counts['wrong_in_choices_no_accepted_reply'], 1)
        self.assertEqual(counts['wrong_truth_outside_choices'], 1)


if __name__ == '__main__':
    unittest.main()
