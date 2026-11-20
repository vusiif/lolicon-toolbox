"""Reference-blind intake contract for cached AGY single-window replies.

This classifies data, not processes: it never retries, releases reservations,
grants permissions, calls a service, or performs reference-based acceptance.
Recovery is opt-in and still requires a separate real-application guard.
"""
from dataclasses import dataclass
import json


@dataclass(frozen=True)
class Outcome:
    action: str  # accept, recoverable, fallback, attention
    reason: str
    picks: dict | None = None
    channel: str | None = None
    raw_json_valid: bool = False
    outer_fence_removed: bool = False
    schema_matches: bool | None = None


def validate_picks(payload, choices):
    if not isinstance(choices, dict) or not choices:
        raise ValueError("Task choices must be a nonempty object")
    allowed = {}
    for slot, values in choices.items():
        if not isinstance(slot, str) or not isinstance(values, (str, list, tuple)) or not values:
            raise ValueError("Invalid task choices")
        if any(not isinstance(char, str) or len(char) != 1 for char in values):
            raise ValueError("Every task choice must be one Unicode character")
        allowed[slot] = set(values)
    if not isinstance(payload, dict) or set(payload) != {"picks"} or not isinstance(payload["picks"], dict):
        raise ValueError("invalid_payload_shape")
    picks = payload["picks"]
    if set(picks) != set(allowed):
        raise ValueError("missing_or_extra_slots")
    if any(not isinstance(char, str) or len(char) != 1 or char not in allowed[slot] for slot, char in picks.items()):
        raise ValueError("illegal_choice")
    return dict(picks)


def _text_payload(text):
    if not isinstance(text, str):
        return False, None, False
    try:
        return True, json.loads(text), False
    except (ValueError, RecursionError):
        lines = text.strip().splitlines()
        if len(lines) >= 3 and lines[0] in ("```json", "```") and lines[-1] == "```":
            try:
                return True, json.loads("\n".join(lines[1:-1])), True
            except (ValueError, RecursionError):
                pass
    return False, None, False


def inspect(envelope, choices, *, schema_mode=False, expected_schema=None,
            allow_recovery=False, terminal_confirmed=False, max_text_characters=1_048_576):
    """Require explicit confirmation of a known terminal error before recovery.

    A client timeout never establishes remote completion. Only a terminal
    output-token-limit error with a matching schema and complete official
    structured field is recoverable; arbitrary backend errors are not.
    """
    if not isinstance(envelope, dict):
        return Outcome("attention", "invalid_envelope")
    if envelope.get("finished_reason") == "print_timeout" or envelope.get("status") in ("TIMEOUT", "RUNNING", "PENDING"):
        return Outcome("attention", "client_timeout_remote_completion_unknown")
    text = envelope.get("response", "")
    if isinstance(text, str) and len(text) > max_text_characters:
        return Outcome("fallback", "response_too_large")
    parsed, value, fenced = _text_payload(text)
    structured = envelope.get("structured_output")
    schema_matches = (envelope.get("json_schema") == expected_schema
                      if expected_schema is not None and "json_schema" in envelope else None)
    channel = "structured_output" if schema_mode and isinstance(structured, dict) else "response"
    context = {"channel": channel, "raw_json_valid": parsed and not fenced,
               "outer_fence_removed": fenced, "schema_matches": schema_matches}
    def result(action, reason, picks=None):
        return Outcome(action, reason, picks, **context)
    if envelope.get("denied_actions"):
        return result("fallback", "tool_denied")
    if schema_mode and isinstance(structured, dict):
        # Parsed JSON null is also a conflicting value, not a parse failure.
        if parsed and value != structured:
            return result("attention", "text_structured_conflict")
        payload = structured
    else:
        payload = value if parsed else None
    if schema_mode and schema_matches is False:
        return result("attention", "schema_metadata_mismatch")
    status = envelope.get("status")
    if status != "SUCCESS":
        known_limit = status == "ERROR" and "exceeded the output token limit" in str(envelope.get("error", ""))
        if not known_limit or not terminal_confirmed:
            return result("attention", "backend_error_or_completion_unknown")
        if not allow_recovery:
            return result("fallback", "terminal_output_limit")
        if not schema_mode or not isinstance(structured, dict) or schema_matches is not True:
            return result("fallback", "no_bound_structured_recovery_payload")
        try:
            picks = validate_picks(payload, choices)
        except ValueError as error:
            return result("fallback", str(error))
        return result("recoverable", "terminal_output_limit_with_complete_structured_payload", picks)
    try:
        picks = validate_picks(payload, choices)
    except ValueError as error:
        return result("fallback", str(error))
    return result("accept", "valid_complete_payload", picks)
