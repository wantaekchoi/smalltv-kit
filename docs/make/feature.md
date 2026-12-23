# Make a feature

English · [한국어](feature.ko.md)

A feature is a component or an animated background that is compiled into the firmware. Each one is a directory `features/<name>/`, put in or left out of a build by the `custom_features` list in `platformio.ini`.

## Do the arithmetic first

Before you write code, take the limit rows your feature uses from the [resource table](../reference/budgets.ko.md): what is left of static RAM, the heap a connection takes, the CPU an animation needs. Estimate an animated background's load with the formula in [face budget](../reference/face-budget.ko.md) 「만들기 전에」. If the share left is below 1, change the design.

## The directory

The smallest example is [features/fire/](../../features/fire/): `fire.cpp`, `fire.h`, `schema.json`, `face.json`, `feature.json`.

- The files a directory may hold and the `feature.json` keys are described in the comment at the top of `tools/features.py`.
- The device-side contract is `src/feature_api.h`.
- The design is [ADR-0005](../adr/0005-feature-modules.md) "Decision". The core knows no feature: `make boundary` fails when it does, and `make features` builds the default list minus each feature.
- Record the cost of an animated background in `test/test_gen` (`kCosts`; the test fails when it is missing), then measure it on a device ([face budget](../reference/face-budget.ko.md) 「기기에서 재기」) and correct the numbers.
- When done, add its name to `custom_features`.

## From your own repository

Your features live in your own copy of the kit: [personal copy](personal.md).
