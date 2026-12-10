"""A local host facade that submits each correlated action at most once."""
from __future__ import annotations

from dataclasses import dataclass
import copy
import json
import math
import re
import threading
import time
from functools import wraps
from types import MappingProxyType
from typing import Any, Mapping, Protocol, Iterable
import uuid

from .errors import SDKError
from .registry import (API_VERSION, IDENTIFIER, capability_spec, validate_arguments,
                       validate_request, validate_session)

STATES = frozenset(('accepted', 'pending', 'completed', 'refused', 'cancelled', 'failed', 'indeterminate'))
TERMINAL_STATES = frozenset(('completed', 'refused', 'cancelled', 'failed'))
CLEANUP_STATES = frozenset(('not-required', 'pending', 'complete', 'uncertain'))
_PRIVATE = re.compile(r'token|secret|authorization|password|credential', re.I)


def _serialized(method):
    @wraps(method)
    def call(self, *args, **kwargs):
        with self._lock:
            return method(self, *args, **kwargs)
    return call


class Host(Protocol):
    """Local trusted adapter boundary, not an internet-facing transport."""
    def describe(self) -> dict: ...
    def capabilities(self) -> list[dict]: ...
    def open_client(self, client_id: str, permissions: tuple[str, ...]) -> dict: ...
    def submit(self, request: dict) -> dict: ...
    def status(self, request_id: str, client_id: str, token: str) -> dict: ...
    def cancel(self, request_id: str, client_id: str, token: str) -> dict: ...
    def close_client(self, client_id: str, token: str) -> dict: ...


def _freeze(value):
    if isinstance(value, dict):
        return MappingProxyType({k: _freeze(v) for k, v in value.items()})
    if isinstance(value, list):
        return tuple(_freeze(v) for v in value)
    return value


def _thaw(value):
    if isinstance(value, Mapping):
        return {k: _thaw(v) for k, v in value.items()}
    if isinstance(value, (tuple, list)):
        return [_thaw(v) for v in value]
    return value


def redact(value, secret: str | None = None):
    """Drop private envelope fields; mask the actual lease if a host echoed it."""
    if isinstance(value, Mapping):
        return {k: redact(v, secret) for k, v in value.items()
                if isinstance(k, str) and not _PRIVATE.search(k)}
    if isinstance(value, (tuple, list)):
        return [redact(v, secret) for v in value]
    if isinstance(value, str) and secret:
        return value.replace(secret, '[redacted]')
    return value


@dataclass(frozen=True)
class EntityRef:
    """Opaque, session-bound identity; never a process address or saved handle."""
    session_id: str
    generation: int
    kind: str
    id: str

    def __post_init__(self):
        if any(not isinstance(v, str) or not IDENTIFIER.fullmatch(v)
               for v in (self.session_id, self.kind, self.id)) or type(self.generation) is not int or self.generation < 0:
            raise SDKError('BAD_REFERENCE', 'An opaque entity reference requires a valid session and generation.')

    def require_current(self, session: Mapping):
        current = validate_session(session)
        if (self.session_id, self.generation) != (current['session_id'], current['generation']):
            raise SDKError('STALE_REFERENCE', 'This entity belongs to a different session generation.')
        return self

    def to_dict(self):
        return {'session_id': self.session_id, 'generation': self.generation, 'kind': self.kind, 'id': self.id}


@dataclass(frozen=True)
class Receipt:
    id: str
    client_id: str
    session_id: str
    generation: int
    capability: str
    state: str
    result: Mapping
    error: Mapping | None
    verified: bool
    cleanup: str
    job_id: str | None = None
    api_version: int = API_VERSION

    @property
    def terminal(self):
        return self.state in TERMINAL_STATES and self.cleanup not in ('pending', 'uncertain')

    @property
    def pending(self):
        return not self.terminal

    @property
    def ok(self):
        return self.state == 'completed'

    def to_dict(self):
        value = {key: _thaw(getattr(self, key)) for key in (
            'api_version', 'id', 'client_id', 'session_id', 'generation', 'capability',
            'state', 'result', 'error', 'verified', 'cleanup')}
        if self.job_id is not None:
            value['job_id'] = self.job_id
        return value


def normalize_receipt(value: Mapping, request: Mapping | None = None, *, secret: str | None = None) -> Receipt:
    if not isinstance(value, Mapping):
        raise SDKError('BAD_RECEIPT', 'The host did not return a typed receipt.')
    required = {'api_version', 'id', 'client_id', 'session_id', 'generation', 'capability',
                'state', 'result', 'error', 'verified', 'cleanup'}
    if (not required <= set(value) or not isinstance(value['state'], str) or value['state'] not in STATES or
            not isinstance(value['cleanup'], str) or value['cleanup'] not in CLEANUP_STATES):
        raise SDKError('BAD_RECEIPT', 'The receipt has an unsupported lifecycle or missing fields.')
    if type(value['api_version']) is not int or value['api_version'] != API_VERSION:
        raise SDKError('UNSUPPORTED_API', 'Receipt protocol does not match this SDK.')
    if type(value['generation']) is not int or value['generation'] < 0 or type(value['verified']) is not bool:
        raise SDKError('BAD_RECEIPT', 'Receipt generation or verification must be explicit.')
    for key in ('id', 'client_id', 'session_id'):
        if not isinstance(value[key], str) or not IDENTIFIER.fullmatch(value[key]):
            raise SDKError('BAD_RECEIPT', 'Receipt correlation identity is invalid.')
    capability_spec(value['capability'])
    if request is not None:
        for key in ('id', 'client_id', 'session_id', 'generation', 'capability'):
            if value[key] != request[key]:
                raise SDKError('BAD_RECEIPT', 'The receipt does not belong to the original request.')
        secret = secret or request.get('token')
    if not isinstance(value['result'], Mapping):
        raise SDKError('BAD_RECEIPT', 'Receipt result must be an object.')
    error = value['error']
    if error is not None and (not isinstance(error, Mapping) or set(error) != {'code', 'message'} or
                              any(not isinstance(error[k], str) for k in ('code', 'message'))):
        raise SDKError('BAD_RECEIPT', 'Receipt error must provide code and message.')
    job = value.get('job_id')
    if job is not None and (not isinstance(job, str) or not IDENTIFIER.fullmatch(job)):
        raise SDKError('BAD_RECEIPT', 'Backend job identity is invalid.')
    safe_result, safe_error = redact(value['result'], secret), redact(error, secret)
    try:
        encoded = json.dumps([safe_result, safe_error], allow_nan=False)
    except (ValueError, TypeError, RecursionError) as exc:
        raise SDKError('BAD_RECEIPT', 'Receipt contents must be finite JSON values.') from exc
    if len(encoded.encode('utf-8')) > 1 << 20:
        raise SDKError('BAD_RECEIPT', 'Receipt exceeds its bounded size.')
    if value['state'] != 'completed' and value['verified']:
        raise SDKError('BAD_RECEIPT', 'An incomplete operation cannot claim verified completion.')
    return Receipt(value['id'], value['client_id'], value['session_id'], value['generation'],
                   value['capability'], value['state'], _freeze(safe_result), _freeze(safe_error),
                   value['verified'], value['cleanup'], job)


class Client:
    """Scoped client; a lost submit reply is indeterminate, never re-submitted."""
    def __init__(self, host: Host, *, permissions: Iterable[str] = (), client_id: str | None = None,
                 max_requests: int = 128):
        self._lock = threading.RLock()
        self.host = host
        self.client_id = client_id or uuid.uuid4().hex
        if not isinstance(self.client_id, str) or not IDENTIFIER.fullmatch(self.client_id):
            raise SDKError('BAD_CLIENT', 'Client identity is invalid.')
        if type(max_requests) is not int or not 1 <= max_requests <= 1024:
            raise SDKError('BAD_CLIENT', 'Client request history must be bounded to 1 through 1024.')
        if isinstance(permissions, (str, bytes)):
            raise SDKError('BAD_CLIENT', 'Permissions must be a sequence of semantic scopes.')
        permissions = tuple(permissions)
        if any(not isinstance(p, str) or not IDENTIFIER.fullmatch(p) for p in permissions):
            raise SDKError('BAD_CLIENT', 'Permission names must be semantic identifiers.')
        self.permissions = tuple(sorted(set(permissions)))
        self.session = _freeze(validate_session(host.describe()))
        lease = host.open_client(self.client_id, self.permissions)
        if not isinstance(lease, Mapping) or lease.get('client_id') != self.client_id or not isinstance(lease.get('token'), str):
            raise SDKError('BAD_LEASE', 'Host did not provide the requested scoped client lease.')
        self._token = lease['token']
        if not 16 <= len(self._token) <= 256 or '\0' in self._token:
            raise SDKError('BAD_LEASE', 'Host lease token is malformed.')
        self.max_requests = max_requests
        self._requests: dict[str, dict] = {}
        self._receipts: dict[str, Receipt] = {}
        self._closed = False
        self._close_result: dict | None = None

    def _open(self):
        if self._closed:
            raise SDKError('CLIENT_CLOSED', 'This client lease has already been released.')

    @_serialized
    def describe(self):
        self._open()
        return redact(validate_session(self.host.describe()), self._token)

    @_serialized
    def capabilities(self):
        self._open()
        rows = self.host.capabilities()
        if not isinstance(rows, (tuple, list)) or len(rows) > 256:
            raise SDKError('BAD_CAPABILITIES', 'Host capabilities must be a bounded list.')
        result, seen = [], set()
        for row in rows:
            if not isinstance(row, Mapping) or not {'id', 'available', 'reason', 'evidence'} <= set(row):
                raise SDKError('BAD_CAPABILITIES', 'Host capability status is incomplete.')
            spec = capability_spec(row['id'])
            if row['id'] in seen or type(row['available']) is not bool or not isinstance(row['reason'], str):
                raise SDKError('BAD_CAPABILITIES', 'Host capability status is ambiguous.')
            if row['evidence'] not in ('synthetic', 'experimental', 'verified', 'unsupported', 'unknown'):
                raise SDKError('BAD_CAPABILITIES', 'Host evidence label is invalid.')
            if row['available'] and self.session['context'] not in spec.contexts:
                raise SDKError('BAD_CAPABILITIES', 'Host advertised a capability outside its context.')
            seen.add(row['id'])
            result.append(redact(dict(row), self._token))
        return tuple(result)

    @_serialized
    def plan(self, capability: str, arguments: Mapping | None = None):
        self._open()
        args = validate_arguments(capability, arguments)
        spec = capability_spec(capability)
        if not set(spec.required_permissions) <= set(self.permissions):
            raise SDKError('PERMISSION_DENIED', 'This client lacks the permissions required by the capability.')
        session = validate_session(self.host.describe())
        request = dict(api_version=API_VERSION, id='plan', client_id=self.client_id, token=self._token,
                       session_id=self.session['session_id'], generation=self.session['generation'],
                       capability=capability, arguments=args)
        validate_request(request, session, self.permissions)
        status = next((r for r in self.capabilities() if r['id'] == capability), None)
        if status is None or not status['available']:
            raise SDKError('CAPABILITY_UNAVAILABLE', status['reason'] if status else 'Host does not declare this capability.')
        return {'api_version': API_VERSION, 'capability': capability, 'arguments': args,
                'required_permissions': list(spec.required_permissions), 'side_effects': spec.side_effects,
                'session_id': session['session_id'], 'generation': session['generation'],
                'evidence': status['evidence'], 'dry_run': True}

    def _uncertain(self, request, code, message):
        return normalize_receipt({**{k: request[k] for k in ('api_version', 'id', 'client_id', 'session_id', 'generation', 'capability')},
                                  'state': 'indeterminate', 'result': {},
                                  'error': {'code': code, 'message': message}, 'verified': False,
                                  'cleanup': 'uncertain'}, request)

    @_serialized
    def execute(self, capability: str, arguments: Mapping | None = None, *, request_id: str | None = None):
        self._open()
        args = validate_arguments(capability, arguments)
        request_id = request_id or uuid.uuid4().hex
        if not isinstance(request_id, str) or not IDENTIFIER.fullmatch(request_id):
            raise SDKError('BAD_REQUEST', 'Request identity is invalid.')
        if request_id in self._requests:
            previous = self._requests[request_id]
            if (previous['capability'], previous['arguments']) != (capability, args):
                raise SDKError('REQUEST_CONFLICT', 'An existing request ID cannot identify a different action.')
            return self._receipts[request_id]
        if len(self._requests) >= self.max_requests:
            raise SDKError('HISTORY_FULL', 'Request history is full; close and create a new scoped client.')
        spec = capability_spec(capability)
        if spec.side_effects != 'read' and any(r.pending for r in self._receipts.values()):
            raise SDKError('OPERATION_PENDING', 'Reconcile the outstanding operation before submitting another mutation.')
        self.plan(capability, args)
        request = dict(api_version=API_VERSION, id=request_id, client_id=self.client_id, token=self._token,
                       session_id=self.session['session_id'], generation=self.session['generation'],
                       capability=capability, arguments=args)
        validate_request(request, self.host.describe(), self.permissions)
        self._requests[request_id] = copy.deepcopy(request)
        # Reserve the ID and uncertain receipt BEFORE crossing the mutation boundary.
        self._receipts[request_id] = self._uncertain(request, 'REPLY_PENDING', 'Awaiting the original host submission.')
        try:
            receipt = normalize_receipt(self.host.submit(copy.deepcopy(request)), request)
        except Exception:
            receipt = self._uncertain(request, 'SUBMISSION_UNCERTAIN',
                                      'The host submission may have executed. Query this request ID; do not resend.')
        self._receipts[request_id] = receipt
        return receipt

    def _known(self, request_id):
        self._open()
        if request_id not in self._requests:
            raise SDKError('UNKNOWN_REQUEST', 'This request is not owned by this client.')
        return self._requests[request_id]

    @_serialized
    def status(self, request_id: str):
        request = self._known(request_id)
        if self._receipts[request_id].terminal:
            return self._receipts[request_id]
        try:
            receipt = normalize_receipt(self.host.status(request_id, self.client_id, self._token), request)
        except Exception:
            return self._receipts[request_id]
        self._receipts[request_id] = receipt
        return receipt

    @_serialized
    def cancel(self, request_id: str):
        request = self._known(request_id)
        previous = self._receipts[request_id]
        if previous.terminal:
            return previous
        try:
            receipt = normalize_receipt(self.host.cancel(request_id, self.client_id, self._token), request)
        except Exception:
            return previous
        self._receipts[request_id] = receipt
        return receipt

    def wait(self, request_id: str, *, timeout=5.0, poll_interval=.05,
             clock=time.monotonic, sleep=time.sleep):
        self._known(request_id)
        if type(timeout) not in (int, float) or not math.isfinite(timeout) or not 0 <= timeout <= 300:
            raise SDKError('BAD_TIMEOUT', 'Wait deadline must be finite and between zero and 300 seconds.')
        if type(poll_interval) not in (int, float) or not math.isfinite(poll_interval) or not .001 <= poll_interval <= 5:
            raise SDKError('BAD_TIMEOUT', 'Poll interval must be finite and bounded.')
        deadline = clock() + timeout
        receipt = self._receipts[request_id]
        polls = 0
        while not receipt.terminal and clock() < deadline and polls < 10000:
            receipt = self.status(request_id)
            if receipt.terminal:
                break
            sleep(min(poll_interval, max(0., deadline - clock())))
            polls += 1
        return receipt

    @_serialized
    def refresh_session(self):
        self._open()
        if any(r.pending for r in self._receipts.values()):
            raise SDKError('OPERATION_PENDING', 'An outstanding operation prevents session retargeting.')
        self.session = _freeze(validate_session(self.host.describe()))
        return self.describe()

    @_serialized
    def close(self):
        if self._closed:
            return dict(copy.deepcopy(self._close_result), already_closed=True)
        try:
            result = self.host.close_client(self.client_id, self._token)
        except Exception:
            return {'closed': False, 'cleanup': 'uncertain', 'error': {
                'code': 'CLEANUP_UNCERTAIN',
                'message': 'Client cleanup was not acknowledged. Keep the original client for reconciliation.'}}
        if (not isinstance(result, Mapping) or type(result.get('closed')) is not bool
                or not isinstance(result.get('cleanup'), str) or result['cleanup'] not in CLEANUP_STATES
                or result.get('client_id', self.client_id) != self.client_id):
            return {'closed': False, 'cleanup': 'uncertain', 'error': {
                'code': 'BAD_CLEANUP',
                'message': 'The host did not provide a valid correlated cleanup acknowledgement.'}}
        safe = redact(dict(result), self._token)
        if safe.get('closed') is True:
            self._close_result = copy.deepcopy(safe)
            self._closed = True
            self._token = ''
        return safe

    def __enter__(self):
        self._open()
        return self

    def __exit__(self, exc_type, exc, traceback):
        self.close()
