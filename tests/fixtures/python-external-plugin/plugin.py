"""Minimal entry module used by the external CMake consumer build test."""


def initialize(native):
    return native.plugin_id()
