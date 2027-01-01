"""SSH username selection without a head unit, GUI display, or build payload."""
import argparse
import unittest
from unittest.mock import patch

from installer import nbt_aa_installer as m


class SshUserTest(unittest.TestCase):
    def setUp(self):
        for name in ('paramiko', 'find_port', 'Nbt', 'install'):
            patcher = patch.object(m, name)
            setattr(self, name, patcher.start())
            self.addCleanup(patcher.stop)

    def test_shared_connection_used_by_gui(self):
        args = argparse.Namespace(cli='install', method='ssh', host=m.DEFAULT_HOST, port=None,
                                  password='password', key=None, dry_run=False, root='', force=False,
                                  slot=None, srm=False)
        for port, user, expected in ((22, None, 'root'), (31, None, 'root'), (8000, None, 'admin'),
                                     (8000, 'root', 'root'), (8000, 'custom', 'custom')):
            with self.subTest(port=port, user=user):
                args.user = user
                self.find_port.reset_mock()
                self.find_port.return_value = port
                m.perform(args, print)
                self.find_port.assert_called_once_with(args.host)
                self.assertEqual(self.Nbt.call_args.args[:4], (args.host, port, expected, args.password))

    def test_cli_prompt_matches_auto_detected_connection(self):
        for port, user, expected in ((22, None, 'root'), (31, None, 'root'), (8000, None, 'admin'),
                                     (8000, 'root', 'root'), (8000, 'custom', 'custom')):
            with self.subTest(port=port, user=user):
                self.find_port.reset_mock()
                self.find_port.return_value = port
                self.check_cli(['--user', user] if user is not None else [], port, expected)
                self.find_port.assert_called_once_with(m.DEFAULT_HOST)

    def test_cli_with_explicit_port(self):
        self.check_cli(['--port', '8000'], 8000, 'root')
        self.check_cli(['--port', '8000', '--user', 'custom'], 8000, 'custom')
        self.find_port.assert_not_called()

    def check_cli(self, options, port, user):
        with patch.object(m.sys, 'argv', ['installer', '--cli', 'install', *options]), \
                patch.object(m.getpass, 'getpass', return_value='password') as prompt:
            m.main()
        prompt.assert_called_once_with('%s %s@%s: ' % (m.tr('password'), user, m.DEFAULT_HOST))
        self.assertEqual(self.Nbt.call_args.args[:4], (m.DEFAULT_HOST, port, user, 'password'))


if __name__ == '__main__':
    unittest.main()
