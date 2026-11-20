"""No-network protocol, recovery, and permission-boundary regressions."""
import copy
import json
import unittest

import agy_result as result


class AgyResultTests(unittest.TestCase):
    def setUp(self):
        self.choices = {"1": "甲乙", "2": ["中", "文"]}
        self.payload = {"picks": {"1": "甲", "2": "文"}}
        self.schema = {"type": "object", "test_id": "bound-task-schema"}

    def envelope(self, **extra):
        return {"status": "SUCCESS", "response": json.dumps(self.payload), **extra}

    def test_valid_plain_and_input_not_mutated(self):
        envelope = self.envelope()
        saved = copy.deepcopy(envelope)
        value = result.inspect(envelope, self.choices)
        self.assertEqual(value.action, "accept")
        self.assertTrue(value.raw_json_valid)
        value.picks["1"] = "乙"
        self.assertEqual(envelope, saved)

    def test_structured_only_reply(self):
        envelope = self.envelope(response="", structured_output=self.payload, json_schema=self.schema)
        value = result.inspect(envelope, self.choices, schema_mode=True, expected_schema=self.schema)
        self.assertEqual(value.action, "accept")
        self.assertEqual(value.channel, "structured_output")
        self.assertTrue(value.schema_matches)

    def test_conflicting_text_including_json_null(self):
        for text in ("null", '{"picks":{}}'):
            value = result.inspect(self.envelope(response=text, structured_output=self.payload), self.choices, schema_mode=True)
            self.assertEqual(value.reason, "text_structured_conflict")
            self.assertIsNone(value.picks)

    def test_only_outer_fence_is_normalized(self):
        valid = result.inspect(self.envelope(response="```json\n" + json.dumps(self.payload) + "\n```"), self.choices)
        self.assertEqual(valid.action, "accept")
        self.assertFalse(valid.raw_json_valid)
        self.assertTrue(valid.outer_fence_removed)
        for text in (json.dumps(self.payload) * 2, "Here it is: " + json.dumps(self.payload)):
            self.assertEqual(result.inspect(self.envelope(response=text), self.choices).action, "fallback")

    def test_slots_values_and_extra_fields(self):
        bad = [{"picks": {"1": "甲"}}, {"picks": {"1": "甲", "2": "去"}},
               {"picks": {"1": "甲乙", "2": "文"}}, {**self.payload, "reason": "extra"}]
        for payload in bad:
            self.assertEqual(result.inspect(self.envelope(response=json.dumps(payload)), self.choices).action, "fallback")

    def test_recovery_is_opt_in_bound_and_terminal(self):
        envelope = self.envelope(status="ERROR", error="Your previous response exceeded the output token limit",
                                 structured_output=self.payload, json_schema=self.schema)
        options = {"schema_mode": True, "expected_schema": self.schema}
        self.assertEqual(result.inspect(envelope, self.choices, **options).action, "attention")
        self.assertEqual(result.inspect(envelope, self.choices, terminal_confirmed=True, **options).action, "fallback")
        value = result.inspect(envelope, self.choices, terminal_confirmed=True, allow_recovery=True, **options)
        self.assertEqual(value.action, "recoverable")
        self.assertEqual(value.picks, self.payload["picks"])
        missing = copy.deepcopy(envelope)
        missing.pop("json_schema")
        self.assertNotEqual(result.inspect(missing, self.choices, terminal_confirmed=True, allow_recovery=True, **options).action, "recoverable")

    def test_network_auth_and_timeout_never_recover(self):
        for status, error in (("ERROR", "authentication required"), ("ERROR", "network failed"), ("TIMEOUT", "time limit")):
            envelope = self.envelope(status=status, error=error, structured_output=self.payload, json_schema=self.schema)
            self.assertEqual(result.inspect(envelope, self.choices, schema_mode=True, expected_schema=self.schema,
                                           terminal_confirmed=True, allow_recovery=True).action, "attention")

    def test_permission_failure_never_grants_or_accepts(self):
        envelope = self.envelope(structured_output=self.payload, denied_actions=[{"action": "command"}])
        value = result.inspect(envelope, self.choices, schema_mode=True, allow_recovery=True, terminal_confirmed=True)
        self.assertEqual(value.reason, "tool_denied")
        self.assertIsNone(value.picks)

    def test_real_print_timeout_overrides_stale_output_limit_error(self):
        envelope = self.envelope(status="ERROR", error="previous response exceeded the output token limit",
                                 finished_reason="print_timeout", structured_output=self.payload, json_schema=self.schema)
        value = result.inspect(envelope, self.choices, schema_mode=True, expected_schema=self.schema,
                               terminal_confirmed=True, allow_recovery=True)
        self.assertEqual(value.action, "attention")
        self.assertEqual(value.reason, "client_timeout_remote_completion_unknown")
        self.assertIsNone(value.picks)

    def test_schema_mismatch(self):
        value = result.inspect(self.envelope(structured_output=self.payload, json_schema={}), self.choices,
                               schema_mode=True, expected_schema=self.schema)
        self.assertEqual(value.reason, "schema_metadata_mismatch")

    def test_size_and_deep_json_bounds(self):
        value = result.inspect(self.envelope(response="x" * 101), self.choices, max_text_characters=100)
        self.assertEqual(value.reason, "response_too_large")
        value = result.inspect(self.envelope(response="[" * 3000 + "]" * 3000), self.choices)
        self.assertEqual(value.action, "fallback")


if __name__ == "__main__":
    unittest.main()
