"""Bounded declarative recipes; no expressions, shell commands or native calls."""
from __future__ import annotations

import json
from typing import Mapping

from .errors import SDKError
from .registry import IDENTIFIER, SDK_VERSION, validate_arguments


def validate_recipe(document: Mapping) -> dict:
    if not isinstance(document, Mapping) or set(document) != {'schemaVersion', 'sdk', 'id', 'steps'}:
        raise SDKError('BAD_RECIPE', 'Recipe requires schemaVersion, sdk, id and steps only.')
    if type(document['schemaVersion']) is not int or document['schemaVersion'] != 1 or document['sdk'] != SDK_VERSION:
        raise SDKError('UNSUPPORTED_RECIPE', 'Recipe schema or SDK version is unsupported.')
    if not isinstance(document['id'], str) or not IDENTIFIER.fullmatch(document['id']):
        raise SDKError('BAD_RECIPE', 'Recipe identity is invalid.')
    if not isinstance(document['steps'], list) or not 1 <= len(document['steps']) <= 128:
        raise SDKError('BAD_RECIPE', 'A recipe requires between one and 128 steps.')
    steps, seen = [], set()
    for row in document['steps']:
        if not isinstance(row, Mapping) or set(row) != {'id', 'capability', 'arguments'}:
            raise SDKError('BAD_RECIPE', 'Each step requires an id, capability and literal arguments.')
        if not isinstance(row['id'], str) or not IDENTIFIER.fullmatch(row['id']) or row['id'] in seen:
            raise SDKError('BAD_RECIPE', 'Step identities must be valid and unique.')
        seen.add(row['id'])
        steps.append(dict(id=row['id'], capability=row['capability'],
                          arguments=validate_arguments(row['capability'], row['arguments'])))
    normalized = dict(schemaVersion=1, sdk=SDK_VERSION, id=document['id'], steps=steps)
    if len(json.dumps(normalized, allow_nan=False).encode()) > 65536:
        raise SDKError('BAD_RECIPE', 'Recipe exceeds its 64 KiB size bound.')
    return normalized


def run_recipe(document, client, *, execute=False):
    """Preflight every step. Stop at pending/failure without running later steps.

    A pending run is not permission to invoke this function again: retain and
    reconcile its original request IDs. There is no implicit rollback claim.
    """
    if type(execute) is not bool:
        raise SDKError('BAD_RECIPE', 'Execution must be explicitly true or false.')
    recipe = validate_recipe(document)
    plans = [dict(step_id=row['id'], **client.plan(row['capability'], row['arguments']))
             for row in recipe['steps']]
    result = dict(recipe_id=recipe['id'], sdk=SDK_VERSION, dry_run=not execute,
                  state='planned', plans=plans, receipts=[], next_step=0)
    if not execute:
        return result
    for index, row in enumerate(recipe['steps']):
        try:
            receipt = client.execute(row['capability'], row['arguments'])
        except SDKError as error:
            result.update(state='refused', next_step=index,
                          error={'code': error.code, 'message': error.message},
                          message='Recipe stopped before this step; previous receipts remain available.')
            return result
        result['receipts'].append(dict(step_id=row['id'], **receipt.to_dict()))
        result['next_step'] = index
        if receipt.pending:
            # Effect completion and cleanup completion are separate contracts.
            # A terminal effect with uncertain cleanup must never look like a
            # completed recipe to callers that dispatch on the overall state.
            result['state'] = receipt.state if receipt.state in ('accepted', 'pending', 'indeterminate') else 'pending'
            result['receipt_state'] = receipt.state
            result['cleanup'] = receipt.cleanup
            result['message'] = 'Reconcile the original request before continuing; do not rerun the recipe.'
            return result
        if not receipt.ok:
            result['state'] = receipt.state
            result['message'] = 'Recipe stopped at an explicit host refusal or failure.'
            return result
        result['next_step'] = index + 1
    result['state'] = 'completed'
    return result
