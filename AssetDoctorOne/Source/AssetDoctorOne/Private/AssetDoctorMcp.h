// Copyright Bullet.S. MIT License.

#pragma once

/**
 * The scan and fix as MCP tools (asset_doctor_scan, asset_doctor_fix, asset_doctor_suggest_name) on the engine's own MCP server,
 * so an AI agent connected to the editor finds them without being told. Only when the engine has that server (UE 5.8+) and the
 * project enabled it; otherwise both calls do nothing.
 */
namespace AssetDoctorMcp
{
	void Register();
	void Unregister();
}
