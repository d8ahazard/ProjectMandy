"""Stable, user-readable SDK errors with no host implementation details."""


class SDKError(ValueError):
    def __init__(self, code: str, message: str):
        self.code = str(code)
        self.message = str(message)
        super().__init__(f'{self.code}: {self.message}')
