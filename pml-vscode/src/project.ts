import * as path from 'path';
import * as fs from 'fs';
import { spawn } from 'child_process';
import * as vscode from 'vscode';

// ─── Manifest model (only the fields the tree needs) ─────────────────────────

export interface ManifestAsset {
  id: string;
  family?: string;
  template?: string;
  source?: string;
  tags?: string[];
  variants?: Array<{ id?: string; template?: string }>;
}

export interface ProjectManifest {
  schema?: string;
  name?: string;
  version?: string;
  out?: string;
  exports?: string[];
  assets: ManifestAsset[];
}

export interface ProjectDiagnostic {
  code?: string;
  severity?: string;
  message?: string;
  hint?: string;
  file?: string;
  asset?: string;
  frame?: string;
  path?: string;
}

export interface ProjectBuildReport {
  schema?: string;
  success?: boolean;
  published?: boolean;
  out?: string;
  project?: string;
  counts?: { assets?: number; built?: number; cached?: number; failed?: number };
  diagnostics?: ProjectDiagnostic[];
  sheets?: Array<{ id?: string; frameCount?: number; image?: string }>;
  previews?: string[];
  assets?: Array<{ id?: string; variant?: string; status?: string; outputs?: unknown[] }>;
}

// ─── Binary + manifest resolution ────────────────────────────────────────────

const MANIFEST_NAME = 'pml.project.json';

/** Resolves the pml binary the same way the preview pipeline does. */
export function binaryPath(context: vscode.ExtensionContext): string {
  const custom = vscode.workspace.getConfiguration('pml').get<string>('binaryPath');
  if (custom && fs.existsSync(custom.trim())) {
    return custom.trim();
  }
  const name = process.platform === 'win32' ? 'pml.exe' : 'pml';
  return context.asAbsolutePath(path.join('pml-bin', name));
}

/**
 * Finds the manifest to operate on: the configured override first, then a
 * `pml.project.json` in any workspace folder root.
 */
export function findManifest(): string | null {
  const configured = vscode.workspace.getConfiguration('pml').get<string>('project.manifest');
  if (configured && configured.trim()) {
    const resolved = path.isAbsolute(configured)
      ? configured
      : path.join(vscode.workspace.workspaceFolders?.[0]?.uri.fsPath ?? '', configured);
    if (fs.existsSync(resolved)) {
      return resolved;
    }
  }
  for (const folder of vscode.workspace.workspaceFolders ?? []) {
    const candidate = path.join(folder.uri.fsPath, MANIFEST_NAME);
    if (fs.existsSync(candidate)) {
      return candidate;
    }
  }
  return null;
}

export function readManifest(manifestPath: string): ProjectManifest | null {
  try {
    return JSON.parse(fs.readFileSync(manifestPath, 'utf8')) as ProjectManifest;
  } catch {
    return null;
  }
}

// ─── CLI bridge ──────────────────────────────────────────────────────────────

export interface ProjectRunResult {
  /** Parsed JSON payload (report or validate document). */
  report: ProjectBuildReport;
  /** Process exit code. */
  exitCode: number;
  /** Combined stderr, for failure diagnosis. */
  stderr: string;
}

/**
 * Runs `pml project <subcommand> --manifest <path> --json` and parses stdout.
 *
 * The project commands always emit one JSON document on stdout, so a non-zero
 * exit still carries a usable report (it holds the diagnostics).
 */
export function runProject(
  context: vscode.ExtensionContext,
  subcommand: string,
  args: string[],
  timeoutMs = 600_000,
): Promise<ProjectRunResult> {
  const bin = binaryPath(context);
  return new Promise<ProjectRunResult>((resolve, reject) => {
    if (!fs.existsSync(bin)) {
      reject(new Error(`PML binary not found at "${bin}".`));
      return;
    }
    const argv = ['project', subcommand, ...args, '--json'];
    const child = spawn(bin, argv, {
      cwd: path.dirname(findManifest() ?? process.cwd()),
      windowsHide: true,
    });

    let stdout = '';
    let stderr = '';
    let settled = false;
    let timedOut = false;
    const timer = setTimeout(() => {
      timedOut = true;
      child.kill();
    }, timeoutMs);

    const finish = (fn: () => void) => {
      if (settled) {
        return;
      }
      settled = true;
      clearTimeout(timer);
      fn();
    };

    child.stdout.setEncoding('utf8');
    child.stderr.setEncoding('utf8');
    child.stdout.on('data', (chunk: string) => { stdout += chunk; });
    child.stderr.on('data', (chunk: string) => { stderr += chunk; });
    child.on('error', err => finish(() => reject(err)));
    child.on('close', code => {
      if (timedOut) {
        finish(() => reject(new Error(`pml project ${subcommand} timed out.`)));
        return;
      }
      let report: ProjectBuildReport = {};
      if (stdout.trim()) {
        try {
          report = JSON.parse(stdout) as ProjectBuildReport;
        } catch {
          finish(() => reject(new Error(
            `pml project ${subcommand} produced non-JSON output.\n${stdout.slice(0, 2000)}`,
          )));
          return;
        }
      }
      finish(() => resolve({ report, exitCode: code ?? 0, stderr }));
    });
    child.stdin.end();
  });
}

// ─── Diagnostics bridge ──────────────────────────────────────────────────────

/**
 * Mirrors project diagnostics into the Problems panel, anchored on the
 * manifest document (and on generated JSON sidecars when the report names one).
 */
export function publishProjectDiagnostics(
  collection: vscode.DiagnosticCollection,
  manifestPath: string,
  report: ProjectBuildReport,
): void {
  const entries = report.diagnostics ?? [];
  const byFile = new Map<string, vscode.Diagnostic[]>();
  const push = (file: string, diag: vscode.Diagnostic) => {
    const list = byFile.get(file) ?? [];
    list.push(diag);
    byFile.set(file, list);
  };

  for (const d of entries) {
    const severity =
      d.severity === 'error'
        ? vscode.DiagnosticSeverity.Error
        : d.severity === 'warning'
          ? vscode.DiagnosticSeverity.Warning
          : vscode.DiagnosticSeverity.Information;
    const message = [d.message ?? d.code ?? 'project diagnostic', d.hint ? `\n${d.hint}` : '']
      .join('');
    const diag = new vscode.Diagnostic(
      new vscode.Range(0, 0, 0, 0),
      message,
      severity,
    );
    diag.code = d.code;
    diag.source = 'pml';
    push(d.file ?? manifestPath, diag);
  }

  collection.clear();
  for (const [file, diags] of byFile) {
    collection.set(vscode.Uri.file(file), diags);
  }
}

/** One-line summary for toasts and the status bar. */
export function summarize(report: ProjectBuildReport, kind: 'build' | 'validate'): string {
  const errors = (report.diagnostics ?? []).filter(d => d.severity === 'error').length;
  const warnings = (report.diagnostics ?? []).filter(d => d.severity === 'warning').length;
  if (kind === 'validate') {
    const assets = (report as unknown as { assetCount?: number }).assetCount ?? 0;
    return `${assets} assets · ${errors} error(s) · ${warnings} warning(s)`;
  }
  const c = report.counts ?? {};
  return `${c.built ?? 0} built · ${c.cached ?? 0} cached · ${c.failed ?? 0} failed · ` +
    `${errors} error(s)`;
}