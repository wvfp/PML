import * as path from 'path';
import * as fs from 'fs';
import * as os from 'os';
import { spawn } from 'child_process';
import * as vscode from 'vscode';

// ─── Interfaces ──────────────────────────────────────────────────────────────

/**
 * Represents an error returned by the PML CLI in its JSON output.
 * The structure mirrors the CLI's error payload and supports nested
 * `details` for multi-parse-error scenarios.
 */
export interface RenderError {
  /** Machine-readable error type, e.g. "PMLSyntaxError", "PMLRuntimeError". */
  type: string;
  /** Human-readable error description. */
  message: string;
  /** 1-based line number where the error occurred, if applicable. */
  line?: number;
  /** 1-based column number where the error occurred, if applicable. */
  column?: number;
  /** 1-based exclusive end line from the editor protocol. */
  end_line?: number;
  /** 1-based exclusive end column from the editor protocol. */
  end_column?: number;
  /** Diagnostic severity ("error" or "warning") when provided. */
  severity?: string;
  /** Source file the error refers to, if relevant. */
  filename?: string;
  /** A suggested fix or explanatory hint. */
  hint?: string;
  /** Sub-errors for aggregate errors (e.g. 2 parse errors reported together). */
  details?: RenderError[];
}

export interface SourcePosition {
  line: number;
  column: number;
}

export interface SourceSpan {
  file: string;
  start: SourcePosition;
  end: SourcePosition;
}

export interface SceneNode {
  id: string;
  path: string;
  shape: string;
  source: SourceSpan | null;
  fill?: string | null;
  fill_gradient?: unknown;
  stroke?: string | null;
  stroke_width?: number;
  stroke_align?: string;
  opacity?: number;
  blend_mode?: string;
  transform?: number[];
  params?: Record<string, unknown>;
  metadata?: Record<string, unknown>;
  children?: SceneNode[];
}

export interface SceneSnapshot {
  kind: string;
  width: number;
  height: number;
  background?: string;
  anchor?: string;
  padding?: number;
  is_sprite?: boolean;
  nodes: SceneNode[];
}

/**
 * Result of executing a PML file via the CLI.
 */
export interface RenderResult {
  /** Whether the PML execution completed without errors. */
  success: boolean;
  /** Paths to output files (relative or absolute; CLI returns absolute paths). */
  files: string[];
  /** Error information when `success` is false; null otherwise. */
  error: RenderError | null;
  /** Structured diagnostics (flattened) from the editor protocol. */
  diagnostics: RenderError[];
  /** Editor-protocol version, e.g. "pml.editor/1". */
  protocol?: string;
  /** Scene snapshot when execution succeeded and scene was requested. */
  scene?: SceneSnapshot | null;
  /** Registered compositions from the protocol envelope. */
  compositions?: unknown[];
}

// ─── First-error toast ────────────────────────────────────────────────────────

/**
 * Module-level flag to ensure the toast notification is shown only once per
 * extension session. Reset on any successful execution.
 */
let _firstErrorShown = false;

/**
 * Shows a VSCode error toast on the first execution error in a session.
 * Subsequent errors are silent — they still appear in the diagnostics panel
 * and the WebView, but no toast is shown to avoid spam.
 *
 * Call `resetFirstErrorShown()` on successful execution to allow a fresh
 * toast on the next error.
 *
 * @param type    - Machine-readable error type (e.g. "PMLSyntaxError").
 * @param message - Human-readable error description.
 */
export function notifyErrorOnce(type: string, message: string): void {
  if (!_firstErrorShown) {
    _firstErrorShown = true;
    vscode.window.showErrorMessage(`PML: ${type} - ${message}`);
  }
  // Subsequent errors: silent. Diagnostics/panel handle the rest.
}

/**
 * Resets the first-error-shown flag so the next error triggers a toast again.
 * Call this on every successful execution to allow fresh toasts on subsequent
 * failures.
 */
export function resetFirstErrorShown(): void {
  _firstErrorShown = false;
}

// ─── Helpers ─────────────────────────────────────────────────────────────────

/**
 * Returns a temporary directory path (`<TEMP>/pml-preview/`) and ensures it
 * exists on disk by creating it recursively.
 *
 * Uses `os.tmpdir()` for cross-platform compatibility.
 */
export function getTempDir(): string {
  const dir = path.join(os.tmpdir(), 'pml-preview');
  fs.mkdirSync(dir, { recursive: true });
  return dir;
}

/**
 * Selects the "main" output file from a list of rendered files.
 *
 * Heuristic: prefers the file without `@2x` or `@4x` suffix (i.e. the
 * non-scaled output from render-set). Falls back to the last file.
 *
 * @param files - Array of output file paths (relative or absolute).
 * @returns The selected file path, or `null` if the array is empty.
 */
export function selectMainFile(files: string[]): string | null {
  if (files.length === 0) {
    return null;
  }
  // Prefer first file without @2x/@4x scaling suffix.
  for (const f of files) {
    const basename = path.basename(f);
    if (!/@[2-9]x/.test(basename)) {
      return f;
    }
  }
  return files[files.length - 1];
}

/**
 * Resolves the absolute path to the bundled `pml.exe` (Windows) or `pml`
 * (Linux/macOS) binary using the VSCode extension context.
 *
 * The binary is expected at `pml-bin/pml(.exe)` relative to the extension root.
 *
 * @param context - The VSCode extension context (provides `asAbsolutePath`).
 * @returns The absolute path to the PML binary.
 */
export function resolveBinaryPath(context: vscode.ExtensionContext): string {
  const config = vscode.workspace.getConfiguration('pml');
  const customPath = config.get<string>('binaryPath');
  if (customPath) {
    const trimmed = customPath.trim();
    if (trimmed && fs.existsSync(trimmed)) {
      return trimmed;
    }
    console.warn(`[PML] Custom binary path not found: "${trimmed}", falling back to bundled`);
  }
  const binaryName = process.platform === 'win32' ? 'pml.exe' : 'pml';
  return context.asAbsolutePath(path.join('pml-bin', binaryName));
}

/**
 * Parses a `RenderError` from an unknown JSON value, performing basic shape
 * validation. Returns `null` if the value does not look like an error object.
 */
function parseError(raw: unknown): RenderError | null {
  if (raw === null || typeof raw !== 'object') {
    return null;
  }
  const obj = raw as Record<string, unknown>;
  if (typeof obj.type !== 'string' || typeof obj.message !== 'string') {
    return null;
  }
  const error: RenderError = {
    type: obj.type,
    message: obj.message,
  };
  if (typeof obj.line === 'number') {
    error.line = obj.line;
  }
  if (typeof obj.column === 'number') {
    error.column = obj.column;
  }
  if (typeof obj.end_line === 'number') {
    error.end_line = obj.end_line;
  }
  if (typeof obj.end_column === 'number') {
    error.end_column = obj.end_column;
  }
  if (typeof obj.severity === 'string') {
    error.severity = obj.severity;
  }
  if (typeof obj.filename === 'string') {
    error.filename = obj.filename;
  }
  if (typeof obj.hint === 'string') {
    error.hint = obj.hint;
  }
  if (Array.isArray(obj.details)) {
    error.details = obj.details
      .map((d: unknown) => parseError(d))
      .filter((d: RenderError | null): d is RenderError => d !== null);
  }
  return error;
}

/**
 * Parses the raw stdout string from the PML CLI into a `RenderResult`.
 *
 * Handles both the editor-protocol envelope (`--json --scene`, with
 * `protocol`, `diagnostics` and `files`) and the legacy JSON shape with
 * `success` / `files` / `error`.
 *
 * @param stdout - Raw stdout text (expected to be valid JSON).
 * @returns A `RenderResult` derived from the JSON payload.
 * @throws {Error} If the stdout is not valid JSON or the top-level shape is unrecognised.
 */
function parseCLIOutput(stdout: string): RenderResult {
  let parsed: unknown;
  try {
    parsed = JSON.parse(stdout);
  } catch {
    throw new Error(
      `Failed to parse PML CLI output as JSON.\nRaw output:\n${stdout.slice(0, 2000)}`,
    );
  }

  if (parsed === null || typeof parsed !== 'object') {
    throw new Error(
      `Unexpected PML CLI output type: expected a JSON object, got ${typeof parsed}`,
    );
  }

  const obj = parsed as Record<string, unknown>;

  // ── Validate top-level fields ──────────────────────────────────────────
  const success = typeof obj.success === 'boolean' ? obj.success : false;
  const filesRaw = obj.files;
  const files: string[] = Array.isArray(filesRaw)
    ? filesRaw.filter((f): f is string => typeof f === 'string')
    : [];

  const errorRaw = obj.error;
  const error: RenderError | null =
    errorRaw !== null && errorRaw !== undefined
      ? parseError(errorRaw)
      : null;

  const protocol = typeof obj.protocol === 'string' ? obj.protocol : undefined;

  const diagnostics: RenderError[] = [];
  if (Array.isArray(obj.diagnostics)) {
    for (const entry of obj.diagnostics) {
      const parsedDiag = parseError(entry);
      if (parsedDiag) {
        diagnostics.push(parsedDiag);
      }
    }
  }
  if (diagnostics.length === 0 && error) {
    diagnostics.push(error);
  }

  const scene: SceneSnapshot | null =
    obj.scene !== null && typeof obj.scene === 'object'
      ? (obj.scene as SceneSnapshot)
      : null;
  const compositions: unknown[] = Array.isArray(obj.compositions)
    ? obj.compositions
    : [];

  return { success, files, error, diagnostics, protocol, scene, compositions };
}

// ─── Core ────────────────────────────────────────────────────────────────────

/**
 * Executes a PML source buffer or file through the `pml.exe` CLI and returns
 * the parsed editor-protocol result.
 *
 * The CLI is invoked with `--json --scene` so the output is the stable
 * `pml.editor/1` document (diagnostics with full source ranges, output files,
 * scene snapshot). The binary is spawned directly — no shell involvement.
 *
 * When @p sourceText is supplied the unsaved editor buffer is written to the
 * child's stdin (`--stdin --filename sourceFile`). The real document path is
 * passed as the logical filename so relative imports, source spans and
 * diagnostics all resolve against the actual project file.
 *
 * @param sourceFile - Absolute path to the real `.pml` document.
 * @param cwd        - Working directory for the child process.
 * @param binaryPath - Absolute path to the `pml.exe` binary.
 * @param outputDir  - Optional output directory passed as `-o` (temp preview dir).
 * @param sourceText - Optional in-memory buffer sent over stdin.
 * @returns A promise that resolves to a `RenderResult`.
 * @throws {Error} If the binary is missing, the process times out (30 s),
 *                 exits with a non-zero code without output, or produces
 *                 unparseable output.
 */
export function executePML(
  sourceFile: string,
  cwd: string,
  binaryPath: string,
  outputDir?: string,
  sourceText?: string,
): Promise<RenderResult> {
  return new Promise<RenderResult>((resolve, reject) => {
    // ── Verify binary exists early ───────────────────────────────────────
    if (!fs.existsSync(binaryPath)) {
      reject(
        new Error(
          `PML binary not found at "${binaryPath}". ` +
            `Ensure pml.exe is bundled at pml-bin/pml.exe.`,
        ),
      );
      return;
    }

    const args: string[] = [];
    if (sourceText !== undefined) {
      args.push('--stdin', '--filename', sourceFile);
    } else {
      args.push(sourceFile);
    }
    args.push('--json', '--scene');
    if (outputDir) {
      args.push('-o', outputDir);
    }

    const timeoutMs = 30_000;
    const maxBufferBytes = 10 * 1024 * 1024; // 10 MB

    const child = spawn(binaryPath, args, {
      cwd,
      windowsHide: true,
    });

    let stdout = '';
    let stderr = '';
    let settled = false;
    let timedOut = false;
    let timer: ReturnType<typeof setTimeout> | undefined;

    const settle = (fn: () => void) => {
      if (settled) {
        return;
      }
      settled = true;
      if (timer !== undefined) {
        clearTimeout(timer);
      }
      fn();
    };

    const rejectWith = (message: string) => {
      settle(() => reject(new Error(message)));
    };

    timer = setTimeout(() => {
      timedOut = true;
      child.kill();
    }, timeoutMs);

    child.stdout.setEncoding('utf8');
    child.stderr.setEncoding('utf8');

    child.stdout.on('data', (chunk: string) => {
      stdout += chunk;
      if (Buffer.byteLength(stdout, 'utf8') > maxBufferBytes) {
        child.kill();
        rejectWith(
          `PML output exceeded ${maxBufferBytes} bytes for "${sourceFile}".`,
        );
      }
    });

    child.stderr.on('data', (chunk: string) => {
      stderr += chunk;
      if (Buffer.byteLength(stderr, 'utf8') > maxBufferBytes) {
        child.kill();
        rejectWith(
          `PML stderr exceeded ${maxBufferBytes} bytes for "${sourceFile}".`,
        );
      }
    });

    child.on('error', err => {
      rejectWith(
        `Failed to spawn PML binary "${binaryPath}": ${err.message}`,
      );
    });

    child.on('close', code => {
      if (settled) {
        return;
      }
      if (timedOut) {
        rejectWith(
          `PML execution timed out after ${timeoutMs / 1000} s. ` +
            `File: "${sourceFile}".`,
        );
        return;
      }

      // Non-zero exit with empty stdout: report stderr when available.
      if (code !== 0 && !stdout) {
        const detail = stderr
          ? `\nStderr:\n${stderr.slice(0, 2000)}`
          : '';
        rejectWith(
          `PML process exited with error for "${sourceFile}".${detail}`,
        );
        return;
      }

      try {
        const result = parseCLIOutput(stdout);
        settle(() => resolve(result));
      } catch (parseError) {
        const stderrHint = stderr
          ? `\nStderr:\n${stderr.slice(0, 2000)}`
          : '';
        rejectWith(
          `Failed to interpret PML CLI output for "${sourceFile}".` +
            stderrHint +
            `\n--- stdout (first 2000 chars) ---\n${stdout.slice(0, 2000)}`,
        );
      }
    });

    // Writing to a child that exits early can emit EPIPE; surface via close/error.
    child.stdin.on('error', () => { /* ignored */ });
    if (sourceText !== undefined) {
      child.stdin.end(sourceText, 'utf8');
    } else {
      child.stdin.end();
    }
  });
}
