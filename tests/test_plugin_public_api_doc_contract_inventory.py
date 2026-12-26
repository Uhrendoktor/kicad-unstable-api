"""Run the declaration-driven public API documentation inventory in plugin CI.

The detailed test cases live in test_public_api_doc_contract_inventory.py. This
plugin-prefixed discovery entry makes the exact same tests run in the repository's
headless Sway plugin-unit-test lane.
"""
from test_public_api_doc_contract_inventory import (
    CppSdkAndPluginMetadataDocumentationTests,
    PublicApiDocumentationInventoryTests,
)
