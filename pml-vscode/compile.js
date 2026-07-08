// Simple script to compile TypeScript with npx
const { execSync } = require('child_process');
try {
  console.log('Compiling TypeScript...');
  execSync('npx tsc -p ./tsconfig.json', { stdio: 'inherit' });
  console.log('TypeScript compilation completed successfully');
} catch (error) {
  console.error('TypeScript compilation failed:', error);
  process.exit(1);
}