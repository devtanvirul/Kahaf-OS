# Administration and customer language

The owner confirmed English for administrators and Bengali for customers on 22 December 2026. This applies to the host and native panels that share these assets. Keep administrator labels, errors, confirmations and accessibility names in English. Keep the taka currency symbol, user-entered names, payment references and portal templates in their original form. Do not translate customer data. Render Bengali portal copy in the template preview and customer endpoint. The frozen v7.3 emulator remains a reference.

Run bash tests/check.sh and bash tests/policy/report_service.sh --browser. Verify payment and recovery dialogs, paired comparison, traffic review, 360px layouts, Bengali customer input and portal delivery in both adapters. Roll back the two JavaScript files and two browser suites together to the parent revision. No migration is involved.

The dedicated mode lab uses English confirmation, rollback, sign-in and revision messages. Its only scope is the isolated mode worker. No customer portal content or frozen emulator assets are included.
