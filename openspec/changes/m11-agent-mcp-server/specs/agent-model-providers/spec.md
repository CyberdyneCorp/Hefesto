## MODIFIED Requirements

### Requirement: Disabled by default, per-project opt-in
For every project, the agent provider SHALL default to "disabled". Enabling a provider SHALL require an explicit user action, and that action SHALL show which data categories will be sent. The provider choice SHALL be stored in the project settings (capability `hefesto-settings`), so a team can pin, for example, "on-prem only" for a confidential project.

A project is confidential when its PDK carries the `confidential` flag, which the user sets per PDK in the PDK manager, or when its project setting `confidential` is true. For a confidential project only on-prem and offline providers SHALL be offered, and a cloud provider already chosen SHALL be refused with a diagnostic naming the flag (Q-AGENT-5, resolved). The MCP server applies its own rule to confidential projects (capability `agent-mcp-server`, "Confidential projects"). The App Store disclosure rules for the agent are open (see Q-AGENT-4).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-10; docs/decisions/open-questions/AGENT.md#Q-AGENT-5)

#### Scenario: Fresh project
- **WHEN** a user opens the agent panel in a new project
- **THEN** Hefesto SHALL ask the user to choose a provider, and SHALL NOT send any data before the choice is made

#### Scenario: Confidential PDK
- **GIVEN** the user marked the installed sky130A as `confidential` and a project uses it
- **WHEN** the user opens the provider choice for that project
- **THEN** only on-prem and offline providers SHALL be offered

#### Scenario: Confidential project setting
- **GIVEN** a project whose settings say `confidential true` and whose chosen provider is a cloud provider
- **WHEN** an agent task starts in that project
- **THEN** Hefesto SHALL refuse the provider with a diagnostic naming the `confidential` setting, and SHALL send no data
